#include "exd/exd_home.h"

#include "base/timer.h"
#include "base/unixtime.h"
#include "data/data_histories.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "exd/exd_config.h"
#include "exd/exd_md3.h"
#include "exd/exd_ai_chat_section.h"
#include "exd/exd_plugins_ui.h"
#include "exd/exd_streamer.h"
#include "exd/exd_update.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_unread_things.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/painter.h"
#include "ui/userpic_view.h"
#include "window/window_session_controller.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_dialogs.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QLocale>
#include <QtWidgets/QApplication>

namespace Exd {
namespace {

constexpr auto kWaitingLimit = 5;
constexpr auto kClockRefresh = crl::time(15000);

[[nodiscard]] QColor Mix(QColor a, QColor b, float64 amount) {
	return QColor(
		int(a.red() + (b.red() - a.red()) * amount),
		int(a.green() + (b.green() - a.green()) * amount),
		int(a.blue() + (b.blue() - a.blue()) * amount));
}

[[nodiscard]] QColor CardBg(float64 over = 0.) {
	return Mix(
		st::windowBg->c,
		st::windowFg->c,
		0.055 + 0.045 * over);
}

[[nodiscard]] QColor TonalBg() {
	return Mix(st::windowBg->c, st::windowBgActive->c, 0.24);
}

} // namespace

struct HomeScreen::Area {
	QRect rect;
	Fn<void()> callback;
	int radius = 0;
	bool card = true;
};

struct HomeScreen::Waiting {
	not_null<History*> history;
	QString name;
	QString preview;
	QString time;
	int unread = 0;
	mutable Ui::PeerUserpicView userpic;
};

HomeScreen::HomeScreen(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: RpWidget(parent)
, _controller(controller) {
	setMouseTracking(true);
	const auto timer = _timerLifetime.make_state<base::Timer>([=] {
		update();
	});
	timer->callEach(kClockRefresh);
	_controller->session().data().unreadBadgeChanges(
	) | rpl::on_next([=] {
		refresh();
	}, lifetime());
	_controller->session().downloaderTaskFinished(
	) | rpl::on_next([=] {
		if (!_waiting.empty()) {
			update();
		}
	}, lifetime());
	refresh();
}

HomeScreen::~HomeScreen() = default;

bool HomeScreen::Enabled() {
	return Md3::Enabled() && Bool(u"md3_home"_q);
}

void HomeScreen::resetPrivacy() {
	if (_revealed && !Bool(u"md3_home_reveal"_q)) {
		_revealed = false;
		update();
	}
}

void HomeScreen::refresh() {
	collect();
	update();
}

void HomeScreen::collect() {
	const auto session = &_controller->session();
	const auto state = session->data().chatsList()->unreadState();
	_unread = std::max(state.chats - state.chatsMuted, 0)
		+ std::max(state.marks - state.marksMuted, 0);
	_mentions = std::max(state.mentions, 0);
	_waiting.clear();
	const auto list = session->data().chatsList()->indexed();
	for (const auto &row : list->all()) {
		const auto history = row->history();
		if (!history) {
			continue;
		}
		if (int(_waiting.size()) < kWaitingLimit
			&& history->peer->isUser()
			&& !history->peer->isSelf()
			&& history->unreadCount() > 0
			&& !history->muted()) {
			const auto item = history->lastMessage();
			_waiting.push_back({
				.history = history,
				.name = history->peer->name(),
				.preview = item
					? item->notificationText().text.simplified()
					: QString(),
				.time = item
					? QLocale().toString(
						base::unixtime::parse(item->date()).time(),
						QLocale::ShortFormat)
					: QString(),
				.unread = history->unreadCount(),
			});
		}
	}
}

int HomeScreen::areaAt(QPoint point) const {
	for (auto i = 0; i != int(_areas.size()); ++i) {
		if (_areas[i].rect.contains(point)) {
			return i;
		}
	}
	return -1;
}

void HomeScreen::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	_areas.clear();

	const auto controller = _controller;
	const auto streamer = Streamer::Active();
	const auto summary = Bool(u"md3_home_summary"_q) && !streamer;
	const auto padding = st::exdHomePadding;
	const auto content = rect().marginsRemoved(
		{ padding, padding, padding, padding });
	const auto width = std::min(content.width(), st::exdHomeMaxWidth);
	const auto left = content.x() + (content.width() - width) / 2;
	auto top = content.y();

	const auto now = base::unixtime::parse(base::unixtime::now());
	p.setPen(st::windowFg);
	p.setFont(st::exdHomeClockFont);
	p.drawText(
		left,
		top + st::exdHomeClockFont->ascent,
		QLocale().toString(now.time(), QLocale::ShortFormat));
	top += st::exdHomeClockFont->height;
	p.setPen(st::windowSubTextFg);
	p.setFont(st::exdHomeDateFont);
	p.drawText(
		left,
		top + st::exdHomeDateFont->ascent,
		QLocale().toString(now.date(), u"dddd, d MMMM"_q));
	top += st::exdHomeDateFont->height + st::exdHomeSkip;

	const auto addArea = [&](QRect rect, int radius, Fn<void()> callback) {
		const auto over = (int(_areas.size()) == _over);
		p.setPen(Qt::NoPen);
		p.setBrush(CardBg(over ? 1. : 0.));
		p.drawRoundedRect(rect, radius, radius);
		_areas.push_back({ rect, std::move(callback), radius });
	};
	const auto paintTonalIcon = [&](
			QRect rect,
			const style::icon &icon) {
		p.setPen(Qt::NoPen);
		p.setBrush(TonalBg());
		const auto radius = rect.height() / 3.;
		p.drawRoundedRect(rect, radius, radius);
		icon.paintInCenter(p, rect, st::windowActiveTextFg->c);
	};

	if (summary) {
		if (!_waiting.empty()) {
			const auto label = _revealed
				? tr::lng_exd_home_hide(tr::now)
				: tr::lng_exd_home_show(tr::now);
			const auto textWidth = st::semiboldFont->width(label);
			const auto button = QRect(
				left + width - textWidth - 2 * st::exdHomeChipPadding,
				content.y() + (st::exdHomeClockFont->height
					- st::exdHomeChipHeight) / 2,
				textWidth + 2 * st::exdHomeChipPadding,
				st::exdHomeChipHeight);
			p.setPen(Qt::NoPen);
			p.setBrush(TonalBg());
			p.drawRoundedRect(
				button,
				button.height() / 2.,
				button.height() / 2.);
			p.setPen(st::windowActiveTextFg);
			p.setFont(st::semiboldFont);
			p.drawText(button, label, style::al_center);
			_areas.push_back({ button, [=] {
				_revealed = !_revealed;
				update();
			}, button.height() / 2, false });
		}

		struct Tile {
			const style::icon *icon = nullptr;
			QString value;
			QString title;
			Fn<void()> callback;
		};
		const auto firstUnread = _waiting.empty()
			? nullptr
			: _waiting.front().history.get();
		const auto tiles = std::array<Tile, 2>{ {
			{
				&st::menuIconChats,
				QString::number(_unread),
				tr::lng_exd_home_unread(tr::now),
				firstUnread
					? Fn<void()>([=] {
						controller->showPeerHistory(firstUnread->peer->id);
					})
					: nullptr,
			},
			{
				&st::menuIconMarkUnread,
				QString::number(_mentions),
				tr::lng_exd_home_mentions(tr::now),
				nullptr,
			},
		} };
		const auto gap = st::exdHomeGap;
		const auto tileWidth = (width - gap) / 2;
		const auto tileHeight = st::exdHomeTileHeight;
		for (auto i = 0; i != int(tiles.size()); ++i) {
			const auto &tile = tiles[i];
			const auto rect = QRect(
				left + i * (tileWidth + gap),
				top,
				tileWidth,
				tileHeight);
			addArea(rect, st::exdHomeRadius, tile.callback);
			const auto inner = rect.marginsRemoved(st::exdHomeTilePadding);
			paintTonalIcon(
				QRect(
					inner.topLeft(),
					QSize(st::exdHomeIconSize, st::exdHomeIconSize)),
				*tile.icon);
			auto y = inner.y() + st::exdHomeIconSize + st::exdHomeSmallSkip;
			p.setPen(st::windowFg);
			p.setFont(st::exdHomeValueFont);
			p.drawText(
				inner.x(),
				y + st::exdHomeValueFont->ascent,
				tile.value);
			y += st::exdHomeValueFont->height;
			p.setPen(st::windowSubTextFg);
			p.setFont(st::normalFont);
			p.drawText(
				inner.x(),
				y + st::normalFont->ascent,
				st::normalFont->elided(tile.title, inner.width()));
		}
		top += tileHeight + st::exdHomeSkip;

		if (!_waiting.empty()) {
			const auto rowHeight = st::exdHomeRowHeight + 12;
			const auto photo = rowHeight - 20;
			const auto header = st::exdHomeChipHeight + 2 * gap;
			const auto card = QRect(
				left,
				top,
				width,
				header + rowHeight * int(_waiting.size()) + gap);
			p.setPen(Qt::NoPen);
			p.setBrush(CardBg());
			p.drawRoundedRect(card, st::exdHomeRadius, st::exdHomeRadius);
			const auto padding = st::exdHomeTilePadding.left();
			p.setPen(st::windowFg);
			p.setFont(st::semiboldFont);
			p.drawText(
				QRect(card.x() + padding, card.y(), card.width(), header),
				tr::lng_exd_home_waiting(tr::now),
				style::al_left);
			const auto readAll = tr::lng_exd_home_read_all(tr::now);
			const auto readWidth = st::semiboldFont->width(readAll);
			const auto readRect = QRect(
				card.x() + card.width() - readWidth
					- 2 * st::exdHomeChipPadding - padding + gap,
				card.y() + (header - st::exdHomeChipHeight) / 2,
				readWidth + 2 * st::exdHomeChipPadding,
				st::exdHomeChipHeight);
			const auto readOver = (int(_areas.size()) == _over);
			p.setPen(Qt::NoPen);
			p.setBrush(readOver
				? Mix(TonalBg(), st::windowBgActive->c, 0.15)
				: TonalBg());
			p.drawRoundedRect(
				readRect,
				readRect.height() / 2.,
				readRect.height() / 2.);
			p.setPen(st::windowActiveTextFg);
			p.drawText(readRect, readAll, style::al_center);
			const auto waiting = _waiting;
			_areas.push_back({ readRect, [=] {
				for (const auto &entry : waiting) {
					controller->session().data().histories().readInbox(
						entry.history);
				}
			}, readRect.height() / 2, false });
			auto y = card.y() + header;
			for (const auto &entry : _waiting) {
				const auto row = QRect(
					card.x() + gap,
					y,
					card.width() - 2 * gap,
					rowHeight - 4);
				const auto history = entry.history;
				addArea(row, st::exdHomeRowRadius, [=] {
					controller->showPeerHistory(history->peer->id);
				});
				const auto photoLeft = row.x() + padding - gap;
				const auto photoTop = row.y() + (row.height() - photo) / 2;
				const auto textLeft = photoLeft + photo + st::exdHomeSmallSkip + 2;
				const auto badgeText = (entry.unread > 999)
					? u"999+"_q
					: QString::number(entry.unread);
				const auto badgeHeight = st::semiboldFont->height + 6;
				const auto badgeWidth = std::max(
					st::semiboldFont->width(badgeText) + 14,
					badgeHeight);
				const auto rightEdge = row.x() + row.width() - padding + gap;
				const auto textWidth = std::max(
					rightEdge - textLeft - badgeWidth - st::exdHomeSmallSkip,
					1);
				const auto nameTop = row.y() + (row.height()
					- st::semiboldFont->height
					- st::normalFont->height
					- 2) / 2;
				const auto previewTop = nameTop + st::semiboldFont->height + 2;
				if (_revealed) {
					history->peer->paintUserpic(
						p,
						entry.userpic,
						photoLeft,
						photoTop,
						photo);
					const auto timeWidth = entry.time.isEmpty()
						? 0
						: st::normalFont->width(entry.time);
					p.setPen(st::windowFg);
					p.setFont(st::semiboldFont);
					p.drawText(
						textLeft,
						nameTop + st::semiboldFont->ascent,
						st::semiboldFont->elided(
							entry.name,
							textWidth - (timeWidth ? timeWidth + gap : 0)));
					if (timeWidth) {
						p.setPen(st::windowSubTextFg);
						p.setFont(st::normalFont);
						p.drawText(
							rightEdge - timeWidth,
							nameTop + st::normalFont->ascent,
							entry.time);
					}
					p.setPen(st::windowSubTextFg);
					p.setFont(st::normalFont);
					p.drawText(
						textLeft,
						previewTop + st::normalFont->ascent,
						st::normalFont->elided(entry.preview, textWidth));
				} else {
					const auto placeholder = Mix(CardBg(), st::windowFg->c, 0.12);
					p.setPen(Qt::NoPen);
					p.setBrush(placeholder);
					p.drawEllipse(photoLeft, photoTop, photo, photo);
					const auto bar = st::exdHomeBarHeight;
					const auto nameWidth = std::clamp(
						st::semiboldFont->width(entry.name),
						textWidth / 4,
						textWidth / 2);
					p.drawRoundedRect(
						QRect(
							textLeft,
							nameTop + (st::semiboldFont->height - bar) / 2,
							nameWidth,
							bar),
						bar / 2.,
						bar / 2.);
					p.setBrush(Mix(CardBg(), st::windowFg->c, 0.07));
					p.drawRoundedRect(
						QRect(
							textLeft,
							previewTop + (st::normalFont->height - bar) / 2,
							textWidth * 2 / 3,
							bar),
						bar / 2.,
						bar / 2.);
				}
				const auto badge = QRect(
					rightEdge - badgeWidth,
					_revealed
						? (previewTop + (st::normalFont->height - badgeHeight) / 2)
						: (row.y() + (row.height() - badgeHeight) / 2),
					badgeWidth,
					badgeHeight);
				p.setPen(Qt::NoPen);
				p.setBrush(st::windowBgActive);
				p.drawRoundedRect(badge, badgeHeight / 2., badgeHeight / 2.);
				p.setPen(st::windowFgActive);
				p.setFont(st::semiboldFont);
				p.drawText(badge, badgeText, style::al_center);
				y += rowHeight;
			}
			top = card.y() + card.height() + st::exdHomeSkip;
		}

		struct Recommendation {
			const style::icon *icon = nullptr;
			QString title;
			QString about;
			Fn<void()> callback;
		};
		auto recommendations = std::vector<Recommendation>();
		recommendations.push_back({
			&st::menuIconChannel,
			tr::lng_exd_home_rec_news(tr::now),
			tr::lng_exd_home_rec_news_about(tr::now),
			[=] { controller->openNews(); },
		});
		recommendations.push_back({
			&st::menuIconDownload,
			tr::lng_exd_catalog_nav(tr::now),
			tr::lng_exd_home_rec_catalog_about(tr::now),
			[=] {
				qApp->setProperty("exd_open_exd_catalog", true);
				Plugins::ShowPluginsWindow(controller);
			},
		});
		recommendations.push_back({
			&st::exdMenuIconAi,
			tr::lng_exd_ai_chat(tr::now),
			tr::lng_exd_home_rec_ai_about(tr::now),
			[=] { ShowAiChatSection(controller); },
		});
		p.setPen(st::windowFg);
		p.setFont(st::semiboldFont);
		p.drawText(
			left,
			top + st::semiboldFont->ascent,
			tr::lng_exd_home_recommended(tr::now));
		top += st::semiboldFont->height + st::exdHomeSmallSkip;
		const auto count = int(recommendations.size());
		const auto cardWidth = (width - gap * (count - 1)) / count;
		const auto cardHeight = st::exdHomeRecHeight;
		for (auto i = 0; i != count; ++i) {
			const auto &entry = recommendations[i];
			const auto rect = QRect(
				left + i * (cardWidth + gap),
				top,
				cardWidth,
				cardHeight);
			addArea(rect, st::exdHomeRadius, entry.callback);
			const auto inner = rect.marginsRemoved(st::exdHomeTilePadding);
			paintTonalIcon(
				QRect(
					inner.topLeft(),
					QSize(st::exdHomeIconSize, st::exdHomeIconSize)),
				*entry.icon);
			auto y = inner.y() + st::exdHomeIconSize + st::exdHomeSmallSkip;
			p.setPen(st::windowFg);
			p.setFont(st::semiboldFont);
			p.drawText(
				inner.x(),
				y + st::semiboldFont->ascent,
				st::semiboldFont->elided(entry.title, inner.width()));
			y += st::semiboldFont->height;
			p.setPen(st::windowSubTextFg);
			p.setFont(st::normalFont);
			p.drawText(
				QRect(inner.x(), y, inner.width(), inner.bottom() - y),
				Qt::TextWordWrap,
				entry.about);
		}
	}

	p.setPen(st::windowSubTextFg);
	p.setFont(st::normalFont);
	const auto footer = content.y() + content.height() - st::normalFont->height;
	p.drawText(
		left,
		footer + st::normalFont->ascent,
		u"exDesktop "_q + Update::VersionText());
}

void HomeScreen::mouseMoveEvent(QMouseEvent *e) {
	const auto over = areaAt(e->pos());
	if (_over != over) {
		_over = over;
		setCursor((over >= 0 && _areas[over].callback)
			? style::cur_pointer
			: style::cur_default);
		update();
	}
}

void HomeScreen::leaveEventHook(QEvent *e) {
	if (_over >= 0) {
		_over = -1;
		update();
	}
}

void HomeScreen::mousePressEvent(QMouseEvent *e) {
	_pressed = areaAt(e->pos());
}

void HomeScreen::mouseReleaseEvent(QMouseEvent *e) {
	const auto pressed = std::exchange(_pressed, -1);
	if (pressed >= 0 && pressed == areaAt(e->pos())) {
		if (const auto callback = _areas[pressed].callback) {
			callback();
		}
	}
}

} // namespace Exd
