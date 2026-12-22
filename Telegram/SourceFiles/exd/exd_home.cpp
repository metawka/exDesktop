#include "exd/exd_home.h"
#include "exd/exd_plugins.h"
#include "exd/exd_grouped_row.h"
#include <QtGui/QWheelEvent>

#include "base/timer.h"
#include "boxes/contacts_box.h"
#include "calls/calls_box_controller.h"
#include "data/data_user.h"
#include "core/application.h"
#include "data/data_download_manager.h"
#include "info/downloads/info_downloads_widget.h"
#include "info/info_memento.h"
#include "exd/exd_changelog.h"
#include "exd/exd_feed.h"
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
	QString pill;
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
	shownValue() | rpl::on_next([=](bool visible) {
		_pressed = _over = -1;
		if (visible) {
			refresh();
		} else {
			_offset = 0;
			resetPrivacy();
		}
	}, lifetime());
	Config::Instance().boolChanges(u"streamer_mode"_q)
		| rpl::skip(1)
		| rpl::on_next([=] {
			_pressed = _over = -1;
			setCursor(style::cur_default);
			refresh();
		}, lifetime());
	const auto timer = _timerLifetime.make_state<base::Timer>([=] {
		refreshPills();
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
	refreshPills();
	update();
}

void HomeScreen::refreshPills() {
	auto pills = std::vector<Pill>();
	if (isVisible()) {
		const auto result = Plugins::RunSite(u"home_pills"_q);
		for (const auto &value : result.value(u"value"_q).toArray()) {
			const auto pill = value.toObject();
			pills.push_back({
				pill.value(u"id"_q).toString(),
				pill.value(u"text"_q).toString(),
			});
		}
	}
	_pills = std::move(pills);
	update();
}

void HomeScreen::contextMenuEvent(QContextMenuEvent *e) {
	const auto index = areaAt(e->pos());
	if (index >= 0 && !_areas[index].pill.isEmpty()) {
		Plugins::Call(u"pill_click"_q, QJsonObject{
			{ u"id"_q, _areas[index].pill },
			{ u"long"_q, true },
		});
		refreshPills();
	}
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

void HomeScreen::wheelEvent(QWheelEvent *e) {
	const auto delta = e->pixelDelta().isNull()
		? e->angleDelta().y() * st::exdHomeRowHeight / 120
		: e->pixelDelta().y();
	_offset = std::clamp(_offset - delta, 0, _maxOffset);
	_pressed = _over = -1;
	setCursor(style::cur_default);
	update();
	e->accept();
}

int HomeScreen::areaAt(QPoint point) const {
	point.ry() += _offset;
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
	const auto revealed = _revealed && !streamer;
	const auto summary = Bool(u"md3_home_summary"_q);
	p.translate(0, -_offset);
	const auto grouped = style::Md3Grouped();
	const auto padding = std::min({ st::exdHomePadding, this->width() / 16, height() / 18 });
	const auto content = rect().marginsRemoved(
		{ padding, padding, padding, padding });
	const auto width = std::min(content.width(), st::exdHomeMaxWidth);
	if (width < style::ConvertScale(80)) {
		return;
	}
	const auto left = content.x() + (content.width() - width) / 2;
	auto top = content.y();

	if (Bool(u"md3_home_clock"_q)) {
		const auto now = base::unixtime::parse(base::unixtime::now());
		p.setPen(st::windowFg);
		const auto clock = QLocale().toString(now.time(), QLocale::ShortFormat);
		const auto clockFont = (st::exdHomeClockFont->width(clock) <= width)
			? st::exdHomeClockFont : st::exdHomeValueFont;
		p.setFont(clockFont);
		p.drawText(
			left,
			top + clockFont->ascent,
			clockFont->elided(clock, width));
		top += clockFont->height;
		p.setPen(st::windowSubTextFg);
		p.setFont(st::exdHomeDateFont);
		p.drawText(
			left,
			top + st::exdHomeDateFont->ascent,
			st::exdHomeDateFont->elided(
				langDayOfWeekFull(now.date())
					+ u", "_q
					+ langDayOfMonthFull(now.date()),
				width));
		top += st::exdHomeDateFont->height + st::exdHomeSkip;
	}

	const auto addArea = [&](QRect rect, int radius, Fn<void()> callback,
			bool first, bool last, bool horizontal = false) {
		const auto over = (int(_areas.size()) == _over);
		p.setPen(Qt::NoPen);
		p.setBrush(CardBg(over ? 1. : 0.));
		if (grouped) {
			p.drawPath(Md3::RowShape(rect, first, last, horizontal));
		} else {
			p.drawRoundedRect(rect, radius, radius);
		}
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

	const auto gap = st::exdHomeGap;
	const auto join = grouped ? Md3::RowGap() : gap;
	if (!_pills.empty()) {
		auto x = left;
		const auto chip = st::exdHomeChipHeight;
		for (const auto &pill : _pills) {
			const auto text = st::semiboldFont->elided(
				pill.text,
				width - 2 * st::exdHomeChipPadding);
			const auto chipWidth = st::semiboldFont->width(text)
				+ 2 * st::exdHomeChipPadding;
			if (x > left && x + chipWidth > left + width) {
				x = left;
				top += chip + gap;
			}
			const auto rect = QRect(x, top, chipWidth, chip);
			p.setPen(Qt::NoPen);
			p.setBrush((int(_areas.size()) == _over)
				? Mix(TonalBg(), st::windowBgActive->c, 0.15)
				: TonalBg());
			p.drawRoundedRect(rect, chip / 2., chip / 2.);
			p.setPen(st::windowActiveTextFg);
			p.setFont(st::semiboldFont);
			p.drawText(rect, text, style::al_center);
			const auto id = pill.id;
			_areas.push_back({ rect, [=] {
				Plugins::Call(u"pill_click"_q, QJsonObject{
					{ u"id"_q, id },
				});
				refreshPills();
			}, chip / 2, false, id });
			x += chipWidth + gap;
		}
		top += chip + st::exdHomeSkip;
	}
	if (summary) {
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
		const auto stacked = width < style::ConvertScale(360);
		const auto tileHeight = std::max(st::exdHomeIconSize,
			st::exdHomeValueFont->height + st::normalFont->height) + 3 * gap;
		for (auto i = 0; i != 2; ++i) {
			const auto &tile = tiles[i];
			const auto x = stacked || !i ? 0 : (width - join) / 2 + join;
			const auto rect = QRect(left + x, top + (stacked ? i * (tileHeight + join) : 0),
				stacked || i ? width - x : (width - join) / 2, tileHeight);
			addArea(rect, st::exdHomeRadius, tile.callback, !i, i == 1, !stacked);
			const auto icon = st::exdHomeIconSize;
			paintTonalIcon(QRect(rect.x() + 2 * gap, rect.y() + (tileHeight - icon) / 2,
				icon, icon), *tile.icon);
			const auto tx = rect.x() + 4 * gap + icon;
			const auto room = std::max(1, rect.right() - tx - gap);
			const auto y = rect.y() + (tileHeight - st::exdHomeValueFont->height
				- st::normalFont->height) / 2;
			p.setPen(st::windowFg);
			p.setFont(st::exdHomeValueFont);
			p.drawText(tx, y + st::exdHomeValueFont->ascent,
				st::exdHomeValueFont->elided(tile.value, room));
			p.setPen(st::windowSubTextFg);
			p.setFont(st::normalFont);
			p.drawText(tx, y + st::exdHomeValueFont->height + st::normalFont->ascent,
				st::normalFont->elided(tile.title, room));
		}
		top += (stacked ? 2 * tileHeight + join : tileHeight) + st::exdHomeSkip;
	}
	if (Bool(u"md3_home_waiting"_q) && !_waiting.empty()) {
		const auto photo = style::ConvertScale(44);
		const auto rowHeight = std::max(photo,
			st::semiboldFont->height + st::normalFont->height + 2) + 2 * gap;
		const auto header = st::exdHomeChipHeight + gap;
		const auto card = QRect(left, top, width, header
			+ (rowHeight + join) * int(_waiting.size()) - join);
		const auto padding = gap;
		const auto revealLabel = revealed
			? tr::lng_exd_home_hide(tr::now)
			: tr::lng_exd_home_show(tr::now);
		const auto revealWidth = st::semiboldFont->width(revealLabel);
		const auto revealRect = QRect(
			card.x() + card.width() - revealWidth
				- 2 * st::exdHomeChipPadding - padding + gap,
			card.y() + (header - st::exdHomeChipHeight) / 2,
			revealWidth + 2 * st::exdHomeChipPadding,
			st::exdHomeChipHeight);
		p.setFont(st::semiboldFont);
		p.setPen(st::windowFg);
		const auto labelRoom = streamer ? width : std::max(0, revealRect.x() - left - gap);
		p.drawText(QRect(left, top, labelRoom, header),
			st::semiboldFont->elided(tr::lng_exd_home_waiting(tr::now), labelRoom),
			style::al_left);
		if (!streamer) {
			const auto revealOver = (int(_areas.size()) == _over);
			p.setPen(Qt::NoPen);
			p.setBrush(revealOver
				? Mix(TonalBg(), st::windowBgActive->c, 0.15)
				: TonalBg());
			p.drawRoundedRect(
				revealRect,
				revealRect.height() / 2.,
				revealRect.height() / 2.);
			p.setPen(st::windowActiveTextFg);
			p.drawText(revealRect, revealLabel, style::al_center);
			_areas.push_back({ revealRect, [=] {
				if (Streamer::Active()) {
					return;
				}
				_revealed = !_revealed;
				update();
			}, revealRect.height() / 2, false });
		}
		auto y = card.y() + header;
		for (const auto &entry : _waiting) {
			const auto row = QRect(left, y, width, rowHeight);
			const auto history = entry.history;
			addArea(row, st::exdHomeRowRadius, [=] {
				controller->showPeerHistory(history->peer->id);
			}, &entry == &_waiting.front(), &entry == &_waiting.back());
			const auto photoLeft = row.x() + 2 * padding;
			const auto photoTop = row.y() + (row.height() - photo) / 2;
			const auto textLeft = photoLeft + photo + st::exdHomeSmallSkip + 2;
			const auto badgeText = (entry.unread > 999)
				? u"999+"_q
				: QString::number(entry.unread);
			const auto badgeHeight = st::semiboldFont->height + 6;
			const auto badgeWidth = std::max(
				st::semiboldFont->width(badgeText) + 14,
				badgeHeight);
			const auto rightEdge = row.x() + row.width() - 2 * padding;
			const auto textWidth = std::max(
				rightEdge - textLeft - badgeWidth - st::exdHomeSmallSkip,
				1);
			const auto nameTop = row.y() + (row.height()
				- st::semiboldFont->height
				- st::normalFont->height
				- 2) / 2;
			const auto previewTop = nameTop + st::semiboldFont->height + 2;
			if (revealed) {
				history->peer->paintUserpic(
					p,
					entry.userpic,
					photoLeft,
					photoTop,
					photo);
				const auto timeWidth = (entry.time.isEmpty() || textWidth < 2 * st::normalFont->width(entry.time))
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
				revealed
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
			y += rowHeight + join;
		}
		top = card.y() + card.height() + st::exdHomeSkip;
	}
	if (Bool(u"md3_home_recommendations"_q)) {
		struct Recommendation {
			const style::icon *icon = nullptr;
			QString title;
			QString about;
			Fn<void()> callback;
		};
		auto recommendations = std::vector<Recommendation>();
		recommendations.reserve(10);
		recommendations.push_back({
			&st::menuIconDownload,
			tr::lng_all_downloads(tr::now),
			tr::lng_exd_home_downloads_tip(tr::now),
			[=] {
				controller->showSection(Info::Downloads::Make(controller->session().user()));
			},
		});
		recommendations.push_back({
			&st::exdIconPlugins,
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
		recommendations.push_back({
			&st::menuIconSavedMessages,
			tr::lng_saved_messages(tr::now),
			tr::lng_exd_home_saved_tip(tr::now),
			[=] { controller->showPeerHistory(controller->session().user()); },
		});
		recommendations.push_back({
			&st::menuIconGroups,
			tr::lng_create_group_title(tr::now),
			tr::lng_exd_home_group_tip(tr::now),
			[=] { controller->showNewGroup(); },
		});
		recommendations.push_back({
			&st::menuIconPhone,
			tr::lng_menu_calls(tr::now),
			tr::lng_exd_home_calls_tip(tr::now),
			[=] { ::Calls::ShowCallsBox(controller); },
		});
		recommendations.push_back({
			&st::menuIconNews,
			tr::lng_menu_news(tr::now),
			tr::lng_exd_home_feed_tip(tr::now),
			[=] { controller->openNews(); },
		});
		recommendations.push_back({
			&st::menuIconInfo,
			tr::lng_exd_update_notes(tr::now),
			tr::lng_exd_home_changes_tip(tr::now),
			[=] { Changelog::Show(controller); },
		});
		recommendations.push_back({
			&st::menuIconUserShow,
			tr::lng_menu_contacts(tr::now),
			tr::lng_exd_home_contacts_tip(tr::now),
			[=] { controller->show(PrepareContactsBox(controller)); },
		});
		recommendations.push_back({
			&st::menuIconChannel,
			tr::lng_create_channel_title(tr::now),
			tr::lng_exd_home_channel_tip(tr::now),
			[=] { controller->showNewChannel(); },
		});
		const auto total = int(recommendations.size());
		const auto count = std::min(3, total);
		const auto first = recommendations.begin();
		const auto daily = QDate::currentDate().toJulianDay() % total;
		std::rotate(first, first + daily, recommendations.end());
		if (Core::App().downloadManager().loadingInProgress(&controller->session())) {
			const auto downloads = std::find_if(first, recommendations.end(),
				[](const Recommendation &entry) { return entry.icon == &st::menuIconDownload; });
			if (downloads != recommendations.end()) {
				std::rotate(first, downloads, downloads + 1);
			}
		}
		const auto more = tr::lng_exd_home_more(tr::now);
		const auto header = st::exdHomeChipHeight;
		const auto buttonWidth = std::min(width, st::semiboldFont->width(more)
			+ 2 * st::exdHomeChipPadding);
		const auto button = QRect(left + width - buttonWidth, top, buttonWidth, header);
		p.setPen(st::windowFg);
		p.setFont(st::semiboldFont);
		p.drawText(QRect(left, top, std::max(0, width - buttonWidth - gap), header),
			st::semiboldFont->elided(tr::lng_exd_home_recommended(tr::now),
				std::max(0, width - buttonWidth - gap)), style::al_left);
		p.setPen(Qt::NoPen);
		p.setBrush((int(_areas.size()) == _over)
			? Mix(TonalBg(), st::windowBgActive->c, 0.15) : TonalBg());
		p.drawRoundedRect(button, header / 2., header / 2.);
		p.setPen(st::windowActiveTextFg);
		p.drawText(button, more, style::al_center);
		_areas.push_back({ button, [=] {
			_suggestion = (_suggestion + count) % total;
			update();
		}, header / 2, false });
		top += header + gap;
		const auto icon = st::exdHomeIconSize;
		const auto textWidth = std::max(1, width - icon - 6 * gap);
		for (auto i = 0; i != count; ++i) {
			const auto &entry = recommendations[(_suggestion + i) % total];
			p.setFont(st::normalFont);
			const auto aboutHeight = p.boundingRect(
				QRect(0, 0, textWidth, 10000), Qt::TextWordWrap, entry.about).height();
			const auto body = st::semiboldFont->height + aboutHeight + gap / 2;
			const auto h = std::max(icon, body) + 3 * gap;
			const auto row = QRect(left, top, width, h);
			addArea(row, st::exdHomeRadius, entry.callback, !i, i == count - 1);
			paintTonalIcon(QRect(left + 2 * gap, top + (h - icon) / 2, icon, icon), *entry.icon);
			const auto x = left + 4 * gap + icon;
			const auto y = top + (h - body) / 2;
			p.setPen(st::windowFg);
			p.setFont(st::semiboldFont);
			p.drawText(x, y + st::semiboldFont->ascent,
				st::semiboldFont->elided(entry.title, textWidth));
			p.setPen(st::windowSubTextFg);
			p.setFont(st::normalFont);
			p.drawText(QRect(x, y + st::semiboldFont->height + gap / 2,
				textWidth, aboutHeight), Qt::TextWordWrap, entry.about);
			top += h + join;
		}
	}

	p.setPen(st::windowSubTextFg);
	p.setFont(st::normalFont);
	const auto footer = std::max(top + st::exdHomeSkip,
		content.y() + content.height() - st::normalFont->height);
	_maxOffset = std::max(0, footer + st::normalFont->height + padding - height());
	if (_offset > _maxOffset) {
		_offset = _maxOffset;
		update();
	}
	if (_maxOffset > 0) {
		const auto size = std::max(1, height() * height() / (height() + _maxOffset));
		const auto y = _offset * (height() - size) / _maxOffset;
		p.fillRect(this->width() - style::ConvertScale(4), y + _offset,
			style::ConvertScale(3), size, st::scrollBarBg);
	}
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
	_pressed = (e->button() == Qt::LeftButton) ? areaAt(e->pos()) : -1;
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
