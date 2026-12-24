#include "exd/exd_player_library.h"

#include "apiwrap.h"
#include "base/random.h"
#include "base/timer.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_click_handler.h"
#include "data/data_file_origin.h"
#include "data/data_messages.h"
#include "data/data_peer.h"
#include "data/data_saved_music.h"
#include "data/data_search_controller.h"
#include "data/data_session.h"
#include "data/data_sparse_ids.h"
#include "data/data_user.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "exd/exd_grouped_row.h"
#include "exd/exd_loading_skeleton.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/media_common.h"
#include "media/player/media_player_instance.h"
#include "storage/storage_shared_media.h"
#include "ui/image/image.h"
#include "ui/painter.h"
#include "ui/text/format_values.h"
#include "ui/empty_userpic.h"
#include "ui/userpic_view.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/popup_menu.h"
#include "ui/widgets/scroll_area.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/wrap/vertical_layout_reorder.h"
#include "window/window_peer_menu.h"
#include "window/window_session_controller.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_media_player.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

namespace Exd::PlayerLibrary {
namespace {

using Type = AudioMsgId::Type;
using PlayerQueue::Track;

constexpr auto kSearchDelay = crl::time(350);
constexpr auto kMaxQueueRows = 200;
constexpr auto kChatsPages = 4;

[[nodiscard]] int S(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] QColor Mix(QColor a, QColor b, float64 k) {
	return anim::color(a, b, k);
}

[[nodiscard]] QString TrackTitle(not_null<DocumentData*> document) {
	const auto song = document->song();
	if (song && !song->title.isEmpty()) {
		return song->title;
	}
	const auto name = document->filename();
	const auto dot = name.lastIndexOf('.');
	return (dot > 0) ? name.mid(0, dot) : name;
}

[[nodiscard]] QString TrackPerformer(not_null<DocumentData*> document) {
	const auto song = document->song();
	return song ? song->performer : QString();
}

[[nodiscard]] bool Playing(const Track &track) {
	const auto current = Media::Player::instance()->current(Type::Song);
	return (current.audio() == track.document)
		&& (current.contextId() == track.id);
}

[[nodiscard]] bool Active() {
	return Media::Player::ShowPauseIcon(
		Media::Player::instance()->getState(Type::Song).state);
}

[[nodiscard]] QString Separator() {
	return QString::fromUtf8(" \xC2\xB7 ");
}

void PaintNote(QPainter &p, QRect rect, QColor color) {
	st::menuIconSoundAdd.paintInCenter(p, rect, color);
}

[[nodiscard]] QImage PrepareCover(const QImage &source, int size, int radius) {
	const auto ratio = style::DevicePixelRatio();
	const auto side = size * ratio;
	const auto scaled = source.scaled(
		side,
		side,
		Qt::KeepAspectRatioByExpanding,
		Qt::SmoothTransformation);
	auto result = QImage(side, side, QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	{
		auto p = QPainter(&result);
		p.setRenderHint(QPainter::Antialiasing);
		auto path = QPainterPath();
		path.addRoundedRect(
			QRectF(0, 0, side, side),
			radius * ratio,
			radius * ratio);
		p.setClipPath(path);
		p.drawImage(
			QPoint(
				(side - scaled.width()) / 2,
				(side - scaled.height()) / 2),
			scaled);
	}
	result.setDevicePixelRatio(ratio);
	return result;
}

// Cover
class Cover final {
public:
	Cover(DocumentData *document, FullMsgId id, int size, int radius)
	: _document(document)
	, _id(id)
	, _size(size)
	, _radius(radius) {
	}

	void paint(QPainter &p, int x, int y) {
		if (_document && !_view) {
			_view = _document->createMediaView();
			_view->thumbnailWanted(Data::FileOriginMessage(_id));
		}
		if (_image.isNull() && _view) {
			if (const auto image = _view->thumbnail()) {
				_image = PrepareCover(image->original(), _size, _radius);
			}
		}
		const auto rect = QRect(x, y, _size, _size);
		if (!_image.isNull()) {
			p.drawImage(rect, _image);
			return;
		}
		const auto colors = Palette();
		p.setPen(Qt::NoPen);
		p.setBrush(colors.raised);
		p.drawRoundedRect(rect, _radius, _radius);
		PaintNote(p, rect, colors.sub);
	}

private:
	DocumentData *_document = nullptr;
	FullMsgId _id;
	int _size = 0;
	int _radius = 0;
	std::shared_ptr<Data::DocumentMedia> _view;
	QImage _image;

};

// Row
constexpr auto kEqualizerFrame = crl::time(40);

class Row final : public Ui::AbstractButton {
public:
	enum class Zone {
		Body,
		First,
		Second,
	};
	struct Descriptor {
		std::optional<Track> track;
		PeerData *peer = nullptr;
		bool profile = false;
		QString title;
		QString subtitle;
		QString value;
		const style::icon *first = nullptr;
		const style::icon *second = nullptr;
		bool handle = false;
		Fn<void(Zone)> callback;
		Fn<void()> menu;
	};

	Row(QWidget *parent, Descriptor data)
	: AbstractButton(parent)
	, _data(std::move(data))
	, _cover(
		_data.track ? _data.track->document : nullptr,
		_data.track ? _data.track->id : FullMsgId(),
		S(44),
		S(12))
	, _equalizer([=] {
		const auto now = crl::now();
		if (now - _equalized >= kEqualizerFrame) {
			_equalized = now;
			update(_equalizerRect);
		}
	}) {
		setMouseTracking(true);
		setAccessibleName(_data.title);
		setClickedCallback([=] {
			if (_data.callback) {
				_data.callback(zoneAt(_press));
			}
		});
	}

	void setShape(bool first, bool last) {
		if (_first != first || _last != last) {
			_first = first;
			_last = last;
			update();
		}
	}

protected:
	int resizeGetHeight(int newWidth) override {
		return S(58) + Md3::RowGap();
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		AbstractButton::mouseMoveEvent(e);
		const auto zone = zoneAt(e->pos());
		if (_zone != zone) {
			_zone = zone;
			update();
		}
	}

	void mousePressEvent(QMouseEvent *e) override {
		_press = e->pos();
		AbstractButton::mousePressEvent(e);
	}

	void leaveEventHook(QEvent *e) override {
		_zone = Zone::Body;
		AbstractButton::leaveEventHook(e);
		update();
	}

	void contextMenuEvent(QContextMenuEvent *e) override {
		if (_data.menu) {
			_data.menu();
		}
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto colors = Palette();
		const auto area = QRectF(0, 0, width(), S(58));
		const auto current = _data.track && Playing(*_data.track);
		p.fillPath(
			Md3::RowShape(area, _first, _last),
			current ? colors.tonal : isOver() ? colors.over : colors.card);

		auto left = S(9);
		if (_data.handle) {
			auto pen = QPen(colors.sub, style::ConvertScaleExact(1.6));
			pen.setCapStyle(Qt::RoundCap);
			p.setPen(pen);
			const auto x = left + S(4);
			const auto y = S(58) / 2;
			p.drawLine(x, y - S(3), x + S(13), y - S(3));
			p.drawLine(x, y + S(3), x + S(13), y + S(3));
			left += S(27);
		}
		const auto cover = QRect(left, S(7), S(44), S(44));
		if (_data.peer && _data.peer->isSelf() && _data.profile) {
			p.setPen(Qt::NoPen);
			p.setBrush(colors.accent);
			p.drawEllipse(cover);
			st::menuIconSoundOn.paintInCenter(p, cover, colors.onAccent);
		} else if (_data.peer && _data.peer->isSelf()) {
			Ui::EmptyUserpic::PaintSavedMessages(
				p,
				cover.x(),
				cover.y(),
				width(),
				cover.width());
		} else if (_data.peer) {
			_data.peer->paintUserpicLeft(
				p,
				_userpic,
				cover.x(),
				cover.y(),
				width(),
				cover.width());
		} else {
			_cover.paint(p, cover.x(), cover.y());
		}
		if (current) {
			paintEqualizer(p, cover);
			if (cover.contains(e->rect())) {
				return;
			}
		} else if (_equalizer.animating()) {
			_equalizer.stop();
		}

		const auto text = cover.x() + cover.width() + S(12);
		const auto right = paintRight(p, colors);
		const auto available = right - text - S(8);
		const auto &titleFont = st::semiboldFont;
		const auto &font = st::normalFont;
		const auto single = _data.subtitle.isEmpty();
		const auto full = titleFont->height
			+ (single ? 0 : (font->height + S(1)));
		const auto top = (S(58) - full) / 2;
		p.setFont(titleFont);
		p.setPen(current ? colors.link : colors.fg);
		p.drawText(
			text,
			top + titleFont->ascent,
			titleFont->elided(_data.title, available));
		if (!single) {
			p.setFont(font);
			p.setPen(colors.sub);
			p.drawText(
				text,
				top + titleFont->height + S(1) + font->ascent,
				font->elided(_data.subtitle, available));
		}
	}

private:
	[[nodiscard]] bool actionsShown() const {
		return isOver() && (_data.first || _data.second);
	}

	[[nodiscard]] QRect zoneRect(Zone zone) const {
		const auto size = S(36);
		const auto index = (zone == Zone::Second || !_data.second) ? 0 : 1;
		return QRect(
			width() - S(9) - size - index * (size + S(2)),
			(S(58) - size) / 2,
			size,
			size);
	}

	[[nodiscard]] Zone zoneAt(QPoint point) const {
		if (_data.second && zoneRect(Zone::Second).contains(point)) {
			return Zone::Second;
		} else if (_data.first && zoneRect(Zone::First).contains(point)) {
			return Zone::First;
		}
		return Zone::Body;
	}

	int paintRight(QPainter &p, const Colors &colors) {
		if (!actionsShown()) {
			if (_data.value.isEmpty()) {
				return width() - S(9);
			}
			const auto &font = st::normalFont;
			const auto x = width() - S(16) - font->width(_data.value);
			p.setFont(font);
			p.setPen(colors.sub);
			p.drawText(
				x,
				(S(58) - font->height) / 2 + font->ascent,
				_data.value);
			return x;
		}
		auto result = width() - S(9);
		const auto paint = [&](Zone zone, const style::icon *icon) {
			if (!icon) {
				return;
			}
			const auto rect = zoneRect(zone);
			if (_zone == zone) {
				p.setPen(Qt::NoPen);
				p.setBrush(colors.raised);
				p.drawEllipse(rect);
			}
			icon->paintInCenter(
				p,
				rect,
				(_zone == zone) ? colors.fg : colors.sub);
			result = std::min(result, rect.x());
		};
		paint(Zone::Second, _data.second);
		paint(Zone::First, _data.first);
		return result;
	}

	void paintEqualizer(QPainter &p, QRect rect) {
		_equalizerRect = rect;
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 115));
		p.drawRoundedRect(rect, S(12), S(12));
		const auto active = Active() && !anim::Disabled();
		if (active != _equalizer.animating()) {
			if (active) {
				_equalizer.start();
			} else {
				_equalizer.stop();
			}
		}
		p.setBrush(Qt::white);
		const auto now = active ? float64(crl::now() % 3600000) : 0.;
		const auto bar = style::ConvertScaleExact(3.);
		const auto step = style::ConvertScaleExact(6.);
		const auto bottom = rect.y() + rect.height() / 2. + S(8);
		for (auto i = 0; i != 3; ++i) {
			const auto wave = active
				? (0.5 + 0.5 * std::sin(now / 210. + i * 2.1))
				: (i == 1 ? 0.6 : 0.25);
			const auto height = S(5) + wave * S(11);
			p.drawRoundedRect(
				QRectF(
					rect.x() + rect.width() / 2. + (i - 1) * step - bar / 2,
					bottom - height,
					bar,
					height),
				bar / 2,
				bar / 2);
		}
	}

	const Descriptor _data;
	Cover _cover;
	Ui::PeerUserpicView _userpic;
	Ui::Animations::Basic _equalizer;
	crl::time _equalized = 0;
	QRect _equalizerRect;
	QPoint _press;
	Zone _zone = Zone::Body;
	bool _first = true;
	bool _last = true;

};

// Chip
class Chip final : public Ui::AbstractButton {
public:
	Chip(QWidget *parent, QString text, Fn<bool()> active)
	: AbstractButton(parent)
	, _text(std::move(text))
	, _active(std::move(active)) {
		setAccessibleName(_text);
		resize(st::semiboldFont->width(_text) + S(28), S(32));
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto colors = Palette();
		const auto active = _active();
		const auto area = QRectF(rect()).marginsRemoved({ .5, .5, .5, .5 });
		if (active) {
			p.setPen(Qt::NoPen);
			p.setBrush(colors.tonal);
		} else {
			p.setPen(QPen(colors.raised, 1.));
			p.setBrush(isOver() ? QBrush(colors.card) : QBrush(Qt::NoBrush));
		}
		p.drawRoundedRect(area, area.height() / 2, area.height() / 2);
		p.setPen(active ? colors.link : colors.sub);
		p.setFont(active ? st::semiboldFont : st::normalFont);
		p.drawText(rect(), Qt::AlignCenter, _text);
	}

private:
	const QString _text;
	const Fn<bool()> _active;

};

// Header
class Header final : public Ui::RpWidget {
public:
	Header(
		QWidget *parent,
		QString text,
		QString value = QString(),
		Fn<void()> clear = nullptr)
	: RpWidget(parent)
	, _text(std::move(text))
	, _value(std::move(value)) {
		if (!clear) {
			return;
		}
		_button = Ui::CreateChild<Ui::AbstractButton>(this);
		_button->setAccessibleName(tr::lng_exd_player_queue_clear(tr::now));
		_button->resize(S(34), S(34));
		_button->setClickedCallback(std::move(clear));
		_button->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(_button);
			auto hq = PainterHighQualityEnabler(p);
			const auto colors = Palette();
			if (_button->isOver()) {
				p.setPen(Qt::NoPen);
				p.setBrush(colors.raised);
				p.drawEllipse(_button->rect());
			}
			st::menuIconDelete.paintInCenter(
				p,
				_button->rect(),
				_button->isOver() ? colors.fg : colors.sub);
		}, _button->lifetime());
		_button->show();
	}

protected:
	int resizeGetHeight(int newWidth) override {
		if (_button) {
			_button->moveToRight(S(4), S(6), newWidth);
		}
		return S(42);
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		const auto colors = Palette();
		const auto baseline = S(13) + st::semiboldFont->ascent;
		p.setFont(st::semiboldFont);
		p.setPen(colors.link);
		p.drawText(S(4), baseline, _text);
		if (!_value.isEmpty()) {
			const auto right = width() - S(_button ? 46 : 10);
			p.setFont(st::normalFont);
			p.setPen(colors.sub);
			p.drawText(
				right - st::normalFont->width(_value),
				baseline,
				_value);
		}
	}

private:
	const QString _text;
	const QString _value;
	Ui::AbstractButton *_button = nullptr;

};

// Empty
class Empty final : public Ui::RpWidget {
public:
	Empty(QWidget *parent, QString title, QString about)
	: RpWidget(parent)
	, _title(std::move(title))
	, _about(std::move(about)) {
	}

protected:
	int resizeGetHeight(int newWidth) override {
		return S(190);
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		const auto colors = Palette();
		PaintNote(p, QRect(0, S(52), width(), S(40)), colors.sub);
		p.setFont(st::semiboldFont);
		p.setPen(colors.fg);
		p.drawText(QRect(0, S(100), width(), S(24)), Qt::AlignCenter, _title);
		p.setFont(st::normalFont);
		p.setPen(colors.sub);
		p.drawText(
			QRect(S(20), S(126), width() - S(40), S(44)),
			Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
			_about);
	}

private:
	const QString _title;
	const QString _about;

};

// Pill
class Pill final : public Ui::AbstractButton {
public:
	Pill(QWidget *parent, QString text, const style::icon &icon, bool primary)
	: AbstractButton(parent)
	, _text(std::move(text))
	, _icon(icon)
	, _primary(primary) {
		setAccessibleName(_text);
		resize(
			st::semiboldFont->width(_text) + _icon.width() + S(40),
			S(40));
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto colors = Palette();
		auto bg = _primary ? colors.accent : colors.raised;
		if (isOver()) {
			bg = Mix(bg, colors.fg, .1);
		}
		const auto fg = _primary ? colors.onAccent : colors.fg;
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect(), height() / 2., height() / 2.);
		_icon.paint(p, S(14), (height() - _icon.height()) / 2, width(), fg);
		p.setPen(fg);
		p.setFont(st::semiboldFont);
		p.drawText(
			S(20) + _icon.width(),
			(height() - st::semiboldFont->height) / 2
				+ st::semiboldFont->ascent,
			_text);
	}

private:
	const QString _text;
	const style::icon &_icon;
	const bool _primary = false;

};

enum class Filter {
	All,
	Profiles,
	Chats,
	Bots,
};

struct Source {
	PeerData *peer = nullptr;
	bool profile = false;

	explicit operator bool() const {
		return peer != nullptr;
	}
};

[[nodiscard]] QString SourceName(const Source &source) {
	return (source.profile && source.peer->isSelf())
		? tr::lng_exd_player_my_music(tr::now)
		: source.peer->isSelf()
		? tr::lng_saved_messages(tr::now)
		: source.peer->name();
}

[[nodiscard]] QString SourceAbout(const Source &source) {
	const auto user = source.peer->asUser();
	return source.profile
		? (source.peer->isSelf()
			? tr::lng_exd_player_source_own(tr::now)
			: tr::lng_exd_player_source_profile(tr::now))
		: (user && user->isBot())
		? tr::lng_exd_player_source_bot(tr::now)
		: source.peer->isBroadcast()
		? tr::lng_exd_player_source_channel(tr::now)
		: tr::lng_exd_player_source_chat(tr::now);
}

} // namespace

Colors Palette() {
	auto result = Colors();
	result.bg = st::windowBg->c;
	result.fg = st::windowFg->c;
	result.sub = st::windowSubTextFg->c;
	result.accent = st::windowBgActive->c;
	result.onAccent = st::windowFgActive->c;
	result.link = st::windowActiveTextFg->c;
	result.side = Mix(result.bg, result.fg, .035);
	result.card = Mix(result.bg, result.fg, .055);
	result.over = Mix(result.bg, result.fg, .09);
	result.raised = Mix(result.bg, result.fg, .12);
	result.tonal = Mix(result.bg, result.accent, .24);
	return result;
}

QString FormatTime(crl::time ms) {
	const auto seconds = std::max(ms, crl::time(0)) / 1000;
	return u"%1:%2"_q
		.arg(seconds / 60)
		.arg(seconds % 60, 2, 10, QChar('0'));
}

// Menu
void FillTrackMenu(
		not_null<Ui::PopupMenu*> menu,
		not_null<Window::SessionController*> controller,
		Track track,
		Callbacks callbacks) {
	const auto document = track.document;
	if (!document || &document->session() != &controller->session()) {
		return;
	}
	const auto weak = base::make_weak(controller.get());
	const auto item = document->owner().message(track.id);
	if (!Playing(track)) {
		const auto add = [=](bool next) {
			PlayerQueue::Add(track, next);
			if (const auto strong = weak.get()) {
				strong->showToast(next
					? tr::lng_exd_player_next_added(tr::now)
					: tr::lng_exd_player_queue_added(tr::now));
			}
		};
		menu->addAction(
			tr::lng_exd_player_play_next(tr::now),
			[=] { add(true); },
			&st::menuIconReorder);
		menu->addAction(
			tr::lng_exd_player_add_queue(tr::now),
			[=] { add(false); },
			&st::menuIconAdd);
	}
	const auto music = &document->owner().savedMusic();
	const auto saved = music->has(document);
	menu->addAction(saved
		? tr::lng_exd_player_profile_remove(tr::now)
		: tr::lng_exd_player_profile_add(tr::now), [=] {
		if (saved) {
			music->remove(document);
		} else {
			music->save(document, Data::FileOriginMessage(track.id));
		}
	}, saved ? &st::menuIconUnfave : &st::menuIconFave);
	if (item && item->isRegular()) {
		menu->addAction(tr::lng_context_to_msg(tr::now), [=] {
			if (callbacks.close) {
				callbacks.close();
			}
			crl::on_main([=] {
				const auto strong = weak.get();
				const auto now = strong
					? strong->session().data().message(track.id)
					: nullptr;
				if (now) {
					strong->showMessage(now);
				}
			});
		}, &st::menuIconShowInChat);
		if (item->allowsForward()) {
			menu->addAction(tr::lng_context_forward_msg(tr::now), [=] {
				if (const auto strong = weak.get()) {
					Window::ShowForwardMessagesBox(
						strong,
						MessageIdsList{ track.id });
				}
			}, &st::menuIconForward);
		}
	}
	menu->addAction(tr::lng_context_save_audio_file(tr::now), [=] {
		DocumentSaveClickHandler::Save(
			Data::FileOriginMessage(track.id),
			document,
			DocumentSaveClickHandler::Mode::ToNewFile);
	}, &st::menuIconDownload);
	const auto performer = TrackPerformer(document);
	if (callbacks.search && !performer.isEmpty()) {
		menu->addAction(tr::lng_exd_player_artist_tracks(tr::now), [=] {
			callbacks.search(performer);
		}, &st::menuIconSearch);
	}
}

// Tabs
Tabs::Tabs(QWidget *parent, Tab tab, Fn<void(Tab)> changed)
: RpWidget(parent)
, _tab(tab)
, _changed(std::move(changed)) {
	setMouseTracking(true);
	setCursor(style::cur_pointer);
}

void Tabs::setTab(Tab tab) {
	if (_tab == tab) {
		return;
	}
	const auto from = _slide.value(float64(int(_tab)));
	_tab = tab;
	_slide.start(
		[=] { update(); },
		from,
		float64(int(tab)),
		260,
		anim::easeOutCubic);
	update();
}

int Tabs::indexAt(QPoint point) const {
	return rect().contains(point)
		? std::clamp(point.x() * 3 / std::max(width(), 1), 0, 2)
		: -1;
}

void Tabs::mouseMoveEvent(QMouseEvent *e) {
	const auto over = indexAt(e->pos());
	if (_over != over) {
		_over = over;
		update();
	}
}

void Tabs::leaveEventHook(QEvent *e) {
	_over = -1;
	update();
}

void Tabs::mousePressEvent(QMouseEvent *e) {
	const auto index = indexAt(e->pos());
	if (e->button() == Qt::LeftButton && index >= 0) {
		setTab(Tab(index));
		_changed(Tab(index));
	}
}

void Tabs::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto colors = Palette();
	p.setPen(Qt::NoPen);
	p.setBrush(colors.card);
	p.drawRoundedRect(rect(), height() / 2., height() / 2.);
	const auto inset = S(4);
	const auto cell = (width() - 2 * inset) / 3.;
	const auto slide = _slide.value(float64(int(_tab)));
	const auto pill = QRectF(
		inset + slide * cell,
		inset,
		cell,
		height() - 2 * inset);
	p.setBrush(colors.accent);
	p.drawRoundedRect(pill, pill.height() / 2, pill.height() / 2);
	const auto names = std::array{
		tr::lng_exd_player_tab_queue(tr::now),
		tr::lng_exd_player_tab_music(tr::now),
		tr::lng_exd_player_tab_lyrics(tr::now),
	};
	p.setFont(st::semiboldFont);
	for (auto i = 0; i != 3; ++i) {
		const auto close = std::clamp(1. - std::abs(slide - i), 0., 1.);
		p.setPen(Mix(
			(_over == i) ? colors.fg : colors.sub,
			colors.onAccent,
			close));
		p.drawText(
			QRectF(inset + i * cell, 0, cell, height()),
			Qt::AlignCenter,
			names[i]);
	}
}

// Panel
struct Panel::Private {
	explicit Private(not_null<Window::SessionController*> controller)
	: controller(controller)
	, searchTimer([=] { startSearch(); })
	, rebuildTimer([=] { rebuild(); }) {
	}

	~Private() {
		cancelRequests();
	}

	struct Chat {
		std::vector<Track> tracks;
		MsgId last = 0;
		int total = -1;
		bool loaded = false;
		mtpRequestId requestId = 0;
	};

	const not_null<Window::SessionController*> controller;
	Panel *widget = nullptr;
	Fn<void()> close;
	Tab tab = Tab::Queue;
	Filter filter = Filter::All;
	Source opened;
	QString query;

	Ui::RpWidget *searchWrap = nullptr;
	Ui::InputField *field = nullptr;
	Ui::RpWidget *chips = nullptr;
	Ui::ScrollArea *scroll = nullptr;
	Ui::VerticalLayout *inner = nullptr;
	std::unique_ptr<Ui::VerticalLayoutReorder> reorder;
	base::unique_qptr<Ui::PopupMenu> menu;
	bool dragging = false;

	std::vector<not_null<PeerData*>> chats;
	std::map<not_null<PeerData*>, Chat> loaded;
	std::vector<Track> found;
	bool chatsLoaded = false;
	bool foundLoaded = false;
	int chatsPage = 0;
	int32 chatsRate = 0;
	Data::MessagePosition chatsPosition;
	mtpRequestId chatsRequest = 0;
	mtpRequestId foundRequest = 0;
	int generation = 0;
	base::Timer searchTimer;
	base::Timer rebuildTimer;

	[[nodiscard]] Data::SavedMusic &music() const {
		return controller->session().data().savedMusic();
	}

	void cancelRequests();
	void setup(not_null<Panel*> panel);
	void setQuery(const QString &text);
	void layout();
	void rebuildDelayed();
	void rebuild();
	void fillQueue();
	void fillMusic();
	void fillSource();
	void fillSearch();
	void startSearch();
	void loadChats();
	void loadChat(not_null<PeerData*> peer);
	void loadMore();
	void open(Source source);
	void showMenu(const Track &track);
	void playSource(Source source, bool shuffle);

	[[nodiscard]] std::vector<Track> tracks(Source source) const;
	[[nodiscard]] int count(Source source) const;
	[[nodiscard]] std::vector<Source> profiles() const;
	[[nodiscard]] bool shown(Source source) const;

	void addTrack(
		not_null<Ui::VerticalLayout*> to,
		const Track &track,
		Fn<void()> play,
		Fn<void()> remove = nullptr,
		bool handle = false);
	void addSource(not_null<Ui::VerticalLayout*> to, Source source);
	void addSkeleton(int rows);
	void group(not_null<Ui::VerticalLayout*> layout);
	void enableReorder(
		not_null<Ui::VerticalLayout*> layout,
		Fn<void(int, int)> moved);
};

void Panel::Private::cancelRequests() {
	auto &api = controller->session().api();
	api.request(base::take(chatsRequest)).cancel();
	api.request(base::take(foundRequest)).cancel();
	for (auto &[peer, chat] : loaded) {
		api.request(base::take(chat.requestId)).cancel();
	}
}

void Panel::Private::setQuery(const QString &text) {
	const auto now = text.trimmed();
	if (query == now) {
		return;
	}
	query = now;
	found.clear();
	foundLoaded = false;
	searchTimer.callOnce(kSearchDelay);
	rebuildDelayed();
}

void Panel::Private::setup(not_null<Panel*> panel) {
	widget = panel;
	searchWrap = Ui::CreateChild<Ui::RpWidget>(panel.get());
	field = Ui::CreateChild<Ui::InputField>(
		searchWrap,
		st::defaultMultiSelectSearchField,
		tr::lng_exd_player_search());
	field->show();
	searchWrap->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(searchWrap);
		auto hq = PainterHighQualityEnabler(p);
		const auto colors = Palette();
		p.setPen(field->hasFocus()
			? QPen(colors.accent, style::ConvertScaleExact(1.5))
			: QPen(Qt::NoPen));
		p.setBrush(colors.card);
		const auto area = QRectF(searchWrap->rect()).marginsRemoved(
			{ 1., 1., 1., 1. });
		p.drawRoundedRect(area, area.height() / 2., area.height() / 2.);
		st::menuIconSearch.paint(
			p,
			S(14),
			(searchWrap->height() - st::menuIconSearch.height()) / 2,
			searchWrap->width(),
			colors.sub);
	}, searchWrap->lifetime());
	field->changes() | rpl::on_next([=] {
		setQuery(field->getLastText());
	}, field->lifetime());
	field->focusedChanges() | rpl::on_next([=] {
		searchWrap->update();
	}, field->lifetime());

	chips = Ui::CreateChild<Ui::RpWidget>(panel.get());
	auto left = 0;
	const auto add = [&](const QString &text, Filter value) {
		const auto chip = Ui::CreateChild<Chip>(chips, text, [=] {
			return filter == value;
		});
		chip->moveToLeft(left, 0);
		chip->show();
		chip->setClickedCallback([=] {
			filter = value;
			chips->update();
			rebuildDelayed();
		});
		left += chip->width() + S(7);
	};
	add(tr::lng_exd_player_filter_all(tr::now), Filter::All);
	add(tr::lng_exd_player_filter_profiles(tr::now), Filter::Profiles);
	add(tr::lng_exd_player_filter_chats(tr::now), Filter::Chats);
	add(tr::lng_exd_player_filter_bots(tr::now), Filter::Bots);
	chips->resize(left, S(32));

	scroll = Ui::CreateChild<Ui::ScrollArea>(
		panel.get(),
		st::defaultSolidScroll);
	scroll->show();
	inner = scroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(scroll)).data();
	scroll->scrollTopChanges() | rpl::on_next([=](int top) {
		if (top + scroll->height() * 2 > inner->height()) {
			loadMore();
		}
	}, scroll->lifetime());

	PlayerQueue::Changes() | rpl::on_next([=] {
		if (tab == Tab::Queue) {
			rebuildDelayed();
		} else {
			inner->update();
		}
	}, panel->lifetime());
	Media::Player::instance()->updatedNotifier(
	) | rpl::map([](const Media::Player::TrackState &) {
		return Active();
	}) | rpl::distinct_until_changed() | rpl::on_next([=](bool) {
		inner->update();
	}, panel->lifetime());
	controller->session().downloaderTaskFinished(
	) | rpl::on_next([=] {
		inner->update();
	}, panel->lifetime());
	music().changed() | rpl::on_next([=](PeerId) {
		if (tab == Tab::Music) {
			rebuildDelayed();
		}
	}, panel->lifetime());
}

void Panel::Private::layout() {
	const auto width = widget->width();
	const auto search = (tab == Tab::Music) && !opened;
	searchWrap->setVisible(search);
	chips->setVisible(search);
	auto top = 0;
	if (search) {
		searchWrap->setGeometry(0, 0, width - S(12), S(44));
		const auto left = S(44);
		field->resizeToWidth(searchWrap->width() - left - S(16));
		field->moveToLeft(
			left,
			(S(44) - field->height()) / 2,
			searchWrap->width());
		chips->moveToLeft(0, S(55), width);
		top = S(55) + chips->height();
	}
	scroll->setGeometry(0, top, width, std::max(widget->height() - top, 0));
	inner->resizeToWidth(std::max(width - S(12), S(100)));
}

void Panel::Private::rebuildDelayed() {
	if (!dragging && !rebuildTimer.isActive()) {
		rebuildTimer.callOnce(0);
	}
}

void Panel::Private::rebuild() {
	if (dragging || !inner) {
		return;
	}
	rebuildTimer.cancel();
	const auto top = scroll->scrollTop();
	reorder = nullptr;
	inner->clear();
	if (tab == Tab::Queue) {
		fillQueue();
	} else if (tab == Tab::Music) {
		if (opened) {
			fillSource();
		} else if (query.isEmpty()) {
			fillMusic();
		} else {
			fillSearch();
		}
	}
	inner->add(object_ptr<Ui::FixedHeightWidget>(inner, S(20)));
	layout();
	scroll->scrollToY(top);
	if (reorder) {
		reorder->start();
	}
}

void Panel::Private::group(not_null<Ui::VerticalLayout*> layout) {
	const auto count = layout->count();
	for (auto i = 0; i != count; ++i) {
		static_cast<Row*>(layout->widgetAt(i).get())->setShape(
			!i,
			(i + 1 == count));
	}
}

void Panel::Private::addSkeleton(int rows) {
	inner->add(object_ptr<Ui::FixedHeightWidget>(inner, S(12)));
	LoadingSkeleton::Add(inner, LoadingSkeleton::Shape::Rows, rows);
}

void Panel::Private::enableReorder(
		not_null<Ui::VerticalLayout*> layout,
		Fn<void(int, int)> moved) {
	reorder = std::make_unique<Ui::VerticalLayoutReorder>(layout, scroll);
	reorder->updates() | rpl::on_next([=](
			Ui::VerticalLayoutReorder::Single data) {
		using State = Ui::VerticalLayoutReorder::State;
		if (data.state == State::Started) {
			dragging = true;
			return;
		}
		const auto applied = (data.state == State::Applied);
		const auto from = data.oldPosition;
		const auto to = data.newPosition;
		crl::on_main(widget, [=] {
			dragging = false;
			if (applied && from != to) {
				moved(from, to);
			}
			rebuildDelayed();
		});
	}, layout->lifetime());
}

void Panel::Private::showMenu(const Track &track) {
	menu = base::make_unique_q<Ui::PopupMenu>(
		widget,
		st::popupMenuWithIcons);
	FillTrackMenu(menu.get(), controller, track, {
		.close = close,
		.search = [=](QString text) { widget->search(text); },
	});
	if (!menu->empty()) {
		menu->popup(QCursor::pos());
	}
}

void Panel::Private::addTrack(
		not_null<Ui::VerticalLayout*> to,
		const Track &track,
		Fn<void()> play,
		Fn<void()> remove,
		bool handle) {
	const auto document = not_null(track.document);
	const auto current = Playing(track);
	auto data = Row::Descriptor();
	data.track = track;
	data.title = TrackTitle(document);
	data.subtitle = TrackPerformer(document);
	data.value = FormatTime(document->duration());
	data.first = current
		? nullptr
		: remove
		? &st::menuIconRemove
		: &st::menuIconAdd;
	data.second = &st::infoTopBarMenuActive;
	data.handle = handle;
	data.callback = [=](Row::Zone zone) {
		if (dragging) {
			return;
		} else if (zone == Row::Zone::Second) {
			showMenu(track);
		} else if (zone == Row::Zone::First) {
			if (remove) {
				remove();
			} else {
				PlayerQueue::Add(track, false);
				controller->showToast(tr::lng_exd_player_queue_added(tr::now));
			}
		} else if (Playing(track)) {
			Media::Player::instance()->playPause(Type::Song);
		} else {
			play();
		}
	};
	data.menu = [=] { showMenu(track); };
	to->add(object_ptr<Row>(to, std::move(data)));
}

void Panel::Private::addSource(
		not_null<Ui::VerticalLayout*> to,
		Source source) {
	const auto total = count(source);
	auto data = Row::Descriptor();
	data.peer = source.peer;
	data.profile = source.profile;
	data.title = SourceName(source);
	data.subtitle = SourceAbout(source);
	data.value = (total >= 0) ? QString::number(total) : QString();
	data.callback = [=](Row::Zone) { open(source); };
	to->add(object_ptr<Row>(to, std::move(data)));
}

// Queue
void Panel::Private::fillQueue() {
	const auto list = PlayerQueue::List();
	const auto index = PlayerQueue::CurrentIndex(list);
	if (list.empty() || index < 0) {
		inner->add(object_ptr<Empty>(
			inner,
			tr::lng_exd_player_queue_empty(tr::now),
			tr::lng_exd_player_queue_empty_about(tr::now)));
		return;
	}
	const auto size = int(list.size());
	const auto section = [&] {
		return inner->add(object_ptr<Ui::VerticalLayout>(inner));
	};
	const auto play = [](int at) {
		return [=] { PlayerQueue::PlayAt(at); };
	};
	const auto remove = [](int at) {
		return [=] { PlayerQueue::Remove(at); };
	};
	inner->add(object_ptr<Header>(
		inner,
		tr::lng_exd_player_queue_now(tr::now)));
	const auto now = section();
	addTrack(now, list[index], play(index), remove(index));
	group(now);

	const auto rest = size - index - 1;
	auto duration = crl::time();
	for (auto i = index + 1; i < size; ++i) {
		duration += list[i].document->duration();
	}
	inner->add(object_ptr<Header>(
		inner,
		tr::lng_exd_player_queue_next(tr::now),
		rest
			? (tr::lng_exd_player_tracks(tr::now, lt_count, rest)
				+ Separator()
				+ Ui::FormatDurationWords(duration / 1000))
			: QString(),
		rest ? Fn<void()>([] { PlayerQueue::ClearNext(); }) : nullptr));
	if (rest) {
		const auto till = std::min(size, index + 1 + kMaxQueueRows);
		const auto next = section();
		for (auto i = index + 1; i < till; ++i) {
			addTrack(next, list[i], play(i), remove(i), true);
		}
		group(next);
		enableReorder(next, [=](int from, int to) {
			PlayerQueue::Move(index + 1 + from, index + 1 + to);
		});
	} else {
		inner->add(object_ptr<Empty>(
			inner,
			tr::lng_exd_player_queue_done(tr::now),
			tr::lng_exd_player_queue_empty_about(tr::now)));
	}
	if (index > 0) {
		inner->add(object_ptr<Header>(
			inner,
			tr::lng_exd_player_queue_before(tr::now)));
		const auto before = section();
		for (auto i = std::max(index - kMaxQueueRows, 0); i < index; ++i) {
			addTrack(before, list[i], play(i), remove(i));
		}
		group(before);
	}
}

// Sources
bool Panel::Private::shown(Source source) const {
	const auto user = source.peer->asUser();
	const auto bot = user && user->isBot();
	switch (filter) {
	case Filter::All: return true;
	case Filter::Profiles: return source.profile;
	case Filter::Chats: return !source.profile && !bot;
	case Filter::Bots: return !source.profile && bot;
	}
	return true;
}

std::vector<Source> Panel::Private::profiles() const {
	const auto self = controller->session().user();
	auto result = std::vector<Source>();
	result.push_back({ self, true });
	for (const auto &row
		: controller->session().data().chatsList()->indexed()->all()) {
		const auto history = row->history();
		const auto user = history ? history->peer->asUser() : nullptr;
		if (user
			&& !user->isSelf()
			&& music().countKnown(user->id)
			&& music().count(user->id) > 0) {
			result.push_back({ user, true });
		}
	}
	return result;
}

std::vector<Track> Panel::Private::tracks(Source source) const {
	if (source.profile) {
		auto result = std::vector<Track>();
		for (const auto &item : music().list(source.peer->id)) {
			if (const auto track = PlayerQueue::FromItem(item)) {
				result.push_back(*track);
			}
		}
		return result;
	}
	const auto i = loaded.find(source.peer);
	return (i != end(loaded)) ? i->second.tracks : std::vector<Track>();
}

int Panel::Private::count(Source source) const {
	if (source.profile) {
		return music().countKnown(source.peer->id)
			? music().count(source.peer->id)
			: -1;
	}
	const auto i = loaded.find(source.peer);
	return (i != end(loaded)) ? i->second.total : -1;
}

void Panel::Private::open(Source source) {
	opened = source;
	scroll->scrollToY(0);
	loadMore();
	rebuildDelayed();
}

void Panel::Private::fillMusic() {
	const auto add = [&](const QString &title, std::vector<Source> list) {
		list.erase(ranges::remove_if(list, [&](const Source &source) {
			return !shown(source);
		}), end(list));
		if (list.empty()) {
			return;
		}
		if (filter == Filter::All) {
			inner->add(object_ptr<Header>(inner, title));
		}
		const auto rows = inner->add(object_ptr<Ui::VerticalLayout>(inner));
		for (const auto &source : list) {
			addSource(rows, source);
		}
		group(rows);
	};
	add(tr::lng_exd_player_filter_profiles(tr::now), profiles());
	auto list = std::vector<Source>();
	for (const auto &peer : chats) {
		list.push_back({ peer, false });
	}
	add(tr::lng_exd_player_chats(tr::now), std::move(list));
	if (!chatsLoaded && filter != Filter::Profiles) {
		addSkeleton(3);
	}
	loadChats();
}

void Panel::Private::playSource(Source source, bool shuffle) {
	auto list = tracks(source);
	if (list.empty()) {
		return;
	}
	const auto size = int(list.size());
	const auto index = shuffle ? int(base::RandomIndex(size)) : 0;
	const auto shuffled = Core::App().settings().playerOrderMode()
		== Media::OrderMode::Shuffle;
	if (shuffle != shuffled) {
		PlayerQueue::ToggleShuffle();
	}
	PlayerQueue::Play(std::move(list), index, SourceName(source));
}

void Panel::Private::fillSource() {
	const auto source = opened;
	const auto list = tracks(source);
	const auto total = count(source);
	const auto hero = inner->add(object_ptr<Ui::FixedHeightWidget>(
		inner,
		S(116)));
	const auto left = S(52);
	const auto back = Ui::CreateChild<Ui::IconButton>(
		hero,
		st::infoLayerTopBarBack);
	back->setClickedCallback([=] {
		opened = Source();
		scroll->scrollToY(0);
		rebuildDelayed();
	});
	back->moveToLeft(0, 0);
	back->show();
	if (!list.empty()) {
		const auto play = Ui::CreateChild<Pill>(
			hero,
			tr::lng_exd_player_listen(tr::now),
			st::menuIconSoundOn,
			true);
		const auto mix = Ui::CreateChild<Pill>(
			hero,
			tr::lng_exd_player_mix(tr::now),
			st::mediaPlayerShuffleIcon,
			false);
		play->moveToLeft(left, S(62));
		mix->moveToLeft(left + play->width() + S(8), S(62));
		play->setClickedCallback([=] { playSource(source, false); });
		mix->setClickedCallback([=] { playSource(source, true); });
		play->show();
		mix->show();
	}
	hero->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(hero);
		const auto colors = Palette();
		const auto width = hero->width() - left - S(8);
		p.setPen(colors.fg);
		p.setFont(st::boxTitleFont);
		p.drawText(
			left,
			S(6) + st::boxTitleFont->ascent,
			st::boxTitleFont->elided(SourceName(source), width));
		auto about = SourceAbout(source);
		if (total >= 0) {
			about += Separator()
				+ tr::lng_exd_player_tracks(tr::now, lt_count, total);
		}
		p.setPen(colors.sub);
		p.setFont(st::normalFont);
		p.drawText(
			left,
			S(33) + st::normalFont->ascent,
			st::normalFont->elided(about, width));
	}, hero->lifetime());

	const auto own = source.profile && source.peer->isSelf();
	const auto finished = [&] {
		if (source.profile) {
			return music().fullyLoaded(source.peer->id);
		}
		const auto i = loaded.find(source.peer);
		return (i != end(loaded)) && i->second.loaded;
	}();
	if (!list.empty()) {
		const auto rows = inner->add(object_ptr<Ui::VerticalLayout>(inner));
		for (auto i = 0; i != int(list.size()); ++i) {
			addTrack(rows, list[i], [=] {
				PlayerQueue::Play(tracks(source), i, SourceName(source));
			}, nullptr, own);
		}
		group(rows);
		if (own) {
			enableReorder(rows, [=](int from, int to) {
				music().reorder(from, to);
			});
		}
	}
	if (!finished) {
		addSkeleton(list.empty() ? 6 : 2);
		loadMore();
	} else if (list.empty()) {
		inner->add(object_ptr<Empty>(
			inner,
			tr::lng_exd_player_source_empty(tr::now),
			QString()));
	}
}

// Search
void Panel::Private::fillSearch() {
	const auto words = query.toLower();
	const auto matches = [&](const QString &text) {
		return text.toLower().contains(words);
	};
	auto sources = profiles();
	for (const auto &peer : chats) {
		sources.push_back({ peer, false });
	}
	auto playlists = std::vector<Source>();
	auto list = std::vector<Track>();
	const auto add = [&](const Track &track) {
		if (!ranges::contains(list, track.document, &Track::document)) {
			list.push_back(track);
		}
	};
	for (const auto &source : sources) {
		if (!shown(source)) {
			continue;
		} else if (matches(SourceName(source))) {
			playlists.push_back(source);
		}
		if (source.profile) {
			for (const auto &track : tracks(source)) {
				if (matches(TrackTitle(track.document)
					+ ' '
					+ TrackPerformer(track.document))) {
					add(track);
				}
			}
		}
	}
	for (const auto &track : found) {
		const auto item = track.document->owner().message(track.id);
		if (item && shown({ item->history()->peer.get(), false })) {
			add(track);
		}
	}
	if (!playlists.empty()) {
		inner->add(object_ptr<Header>(
			inner,
			tr::lng_exd_player_playlists(tr::now)));
		const auto rows = inner->add(object_ptr<Ui::VerticalLayout>(inner));
		for (const auto &source : playlists) {
			addSource(rows, source);
		}
		group(rows);
	}
	if (!list.empty()) {
		inner->add(object_ptr<Header>(
			inner,
			tr::lng_exd_player_tracks_title(tr::now),
			QString::number(list.size())));
		const auto rows = inner->add(object_ptr<Ui::VerticalLayout>(inner));
		const auto title = query;
		const auto shared = std::make_shared<std::vector<Track>>(list);
		for (auto i = 0; i != int(list.size()); ++i) {
			addTrack(rows, list[i], [=] {
				PlayerQueue::Play(*shared, i, title);
			});
		}
		group(rows);
	}
	if (!foundLoaded) {
		addSkeleton(3);
	} else if (playlists.empty() && list.empty()) {
		inner->add(object_ptr<Empty>(
			inner,
			tr::lng_exd_player_not_found(tr::now),
			tr::lng_exd_player_not_found_about(tr::now)));
	}
}

void Panel::Private::startSearch() {
	auto &api = controller->session().api();
	api.request(base::take(foundRequest)).cancel();
	const auto now = ++generation;
	if (query.isEmpty()) {
		return;
	}
	foundRequest = api.requestGlobalMedia(
		Storage::SharedMediaType::MusicFile,
		query,
		0,
		Data::MessagePosition(),
		false,
		crl::guard(widget, [=](Api::GlobalMediaResult result) {
			if (generation != now) {
				return;
			}
			foundRequest = 0;
			foundLoaded = true;
			for (const auto &position : result.messageIds) {
				const auto item = controller->session().data().message(
					position.fullId);
				if (const auto track = PlayerQueue::FromItem(item)) {
					found.push_back(*track);
				}
			}
			rebuildDelayed();
		}));
}

// Loading
void Panel::Private::loadChats() {
	if (chatsLoaded || chatsRequest) {
		return;
	}
	chatsRequest = controller->session().api().requestGlobalMedia(
		Storage::SharedMediaType::MusicFile,
		QString(),
		chatsRate,
		chatsPosition,
		false,
		crl::guard(widget, [=](Api::GlobalMediaResult result) {
			chatsRequest = 0;
			for (const auto &position : result.messageIds) {
				const auto item = controller->session().data().message(
					position.fullId);
				if (item) {
					const auto peer = item->history()->peer;
					if (!ranges::contains(chats, peer)) {
						chats.push_back(peer);
					}
				}
			}
			const auto stuck = !result.offsetPosition
				|| (result.offsetPosition.fullId == chatsPosition.fullId);
			chatsRate = result.offsetRate;
			chatsPosition = result.offsetPosition;
			if (result.messageIds.empty()
				|| stuck
				|| ++chatsPage >= kChatsPages) {
				chatsLoaded = true;
			} else {
				loadChats();
			}
			if (tab == Tab::Music && !opened) {
				rebuildDelayed();
			}
		}));
}

void Panel::Private::loadChat(not_null<PeerData*> peer) {
	auto &chat = loaded[peer];
	if (chat.loaded || chat.requestId) {
		return;
	}
	const auto type = Storage::SharedMediaType::MusicFile;
	const auto before = chat.last ? chat.last : MsgId(ServerMaxMsgId - 1);
	const auto direction = Data::LoadDirection::Before;
	auto prepared = Api::PrepareSearchRequest(
		peer,
		MsgId(0),
		PeerId(0),
		type,
		QString(),
		before,
		direction);
	if (!prepared) {
		chat.loaded = true;
		return;
	}
	const auto finish = [=] {
		loaded[peer].requestId = 0;
		if (opened.peer == peer.get() && !opened.profile) {
			rebuildDelayed();
		}
	};
	chat.requestId = controller->session().api().request(
		std::move(*prepared)
	).done(crl::guard(widget, [=](const Api::SearchRequestResult &result) {
		const auto parsed = Api::ParseSearchResult(
			peer,
			type,
			before,
			direction,
			result);
		auto &chat = loaded[peer];
		auto ids = parsed.messageIds;
		ranges::sort(ids, ranges::greater());
		auto added = 0;
		for (const auto &id : ids) {
			const auto track = PlayerQueue::FromItem(
				peer->owner().message(peer->id, id));
			if (track && !ranges::contains(chat.tracks, *track)) {
				chat.tracks.push_back(*track);
				++added;
			}
			if (!chat.last || id < chat.last) {
				chat.last = id;
			}
		}
		const auto size = int(chat.tracks.size());
		chat.loaded = !added || (size >= parsed.fullCount);
		chat.total = chat.loaded ? size : std::max(parsed.fullCount, size);
		finish();
	})).fail(crl::guard(widget, [=] {
		loaded[peer].loaded = true;
		finish();
	})).send();
}

void Panel::Private::loadMore() {
	if (tab != Tab::Music) {
		return;
	} else if (!opened) {
		loadChats();
	} else if (opened.profile) {
		music().loadMore(opened.peer->id);
	} else {
		loadChat(opened.peer);
	}
}

Panel::Panel(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	Fn<void()> close)
: RpWidget(parent)
, _private(std::make_unique<Private>(controller)) {
	_private->close = std::move(close);
	_private->setup(this);
	_private->music().loadIds();
	_private->music().loadMore(controller->session().userPeerId());
}

Panel::~Panel() = default;

void Panel::setTab(Tab tab) {
	if (_private->tab != tab) {
		_private->tab = tab;
		_private->opened = Source();
		_private->scroll->scrollToY(0);
	}
	setVisible(tab != Tab::Lyrics);
	_private->rebuild();
}

void Panel::search(const QString &query) {
	_private->filter = Filter::All;
	_private->opened = Source();
	_private->tab = Tab::Music;
	_private->field->setText(query);
	_private->setQuery(query);
	show();
	_private->rebuildDelayed();
}

void Panel::resizeEvent(QResizeEvent *e) {
	_private->layout();
}

} // namespace Exd::PlayerLibrary
