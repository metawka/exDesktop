#include "exd/exd_viewer_panels.h"

#include "data/data_peer.h"
#include "data/data_session.h"
#include "exd/exd_md3.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/effects/animation_value.h"
#include "ui/empty_userpic.h"
#include "ui/painter.h"
#include "ui/userpic_view.h"
#include "styles/style_media_view.h"
#include "styles/style_widgets.h"

namespace Exd::Viewer {
namespace {

constexpr auto kOverDuration = crl::time(150);
constexpr auto kShapeDuration = crl::time(260);

[[nodiscard]] int S(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] QColor OverBg() {
	return QColor(255, 255, 255, 26);
}

[[nodiscard]] QColor SubFg() {
	return QColor(163, 168, 176);
}

void PaintPanel(QPainter &p, QRect rect, float64 alpha) {
	auto hq = PainterHighQualityEnabler(p);
	const auto radius = std::min(rect.height() / 2., S(28) * 1.);
	p.setOpacity(alpha);
	p.setPen(Qt::NoPen);
	p.setBrush(PanelBg());
	p.drawRoundedRect(rect, radius, radius);
}

} // namespace

bool Enabled() {
	return Md3::Enabled();
}

QColor PanelBg() {
	return QColor(38, 41, 47, 235);
}

int DockWidth() {
	return S(820);
}

QString ActionText(Action action) {
	switch (action) {
	case Action::ZoomOut: return tr::lng_exd_viewer_zoom_out(tr::now);
	case Action::ZoomReset: return tr::lng_exd_viewer_zoom_reset(tr::now);
	case Action::ZoomIn: return tr::lng_exd_viewer_zoom_in(tr::now);
	case Action::Rotate: return tr::lng_exd_viewer_rotate(tr::now);
	case Action::Recognize: return tr::lng_exd_viewer_text(tr::now);
	case Action::Draw: return tr::lng_exd_viewer_draw(tr::now);
	case Action::Forward: return tr::lng_mediaview_forward(tr::now);
	case Action::Save: return tr::lng_mediaview_save_as(tr::now);
	case Action::More: return tr::lng_exd_viewer_more(tr::now);
	case Action::Back: return tr::lng_exd_viewer_back(tr::now);
	case Action::Ahead: return tr::lng_exd_viewer_ahead(tr::now);
	default: return QString();
	}
}

const style::icon &ActionIcon(Action action) {
	switch (action) {
	case Action::ZoomOut: return st::exdViewerZoomOut;
	case Action::ZoomIn: return st::exdViewerZoomIn;
	case Action::Rotate: return st::mediaviewRotate;
	case Action::Recognize: return st::mediaviewRecognize;
	case Action::Draw: return st::mediaviewDraw;
	case Action::Forward: return st::exdViewerForward;
	case Action::Save: return st::mediaviewSave;
	case Action::Back: return st::exdViewerBack;
	case Action::Ahead: return st::exdViewerAhead;
	default: return st::mediaviewMore;
	}
}

// Button
Button::Button(QWidget *parent, Action action, QSize size)
: AbstractButton(parent)
, _action(action) {
	resize(size);
	setAccessibleName(ActionText(action));
	setToolTip(ActionText(action));
}

Action Button::action() const {
	return _action;
}

void Button::setAlpha(float64 alpha) {
	if (_alpha != alpha) {
		_alpha = alpha;
		update();
	}
}

void Button::setText(const QString &text) {
	if (_text != text) {
		_text = text;
		update();
	}
}

void Button::setChecked(bool checked) {
	if (_checked != checked) {
		_checked = checked;
		update();
	}
}

void Button::onStateChanged(State was, StateChangeSource source) {
	const auto over = isOver();
	if (over != bool(was & StateFlag::Over)) {
		_over.start(
			[=] { update(); },
			over ? 0. : 1.,
			over ? 1. : 0.,
			kOverDuration);
	}
}

void Button::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto over = _over.value(isOver() ? 1. : 0.);
	const auto radius = height() / 2.;
	p.setPen(Qt::NoPen);
	if (_checked) {
		p.setOpacity(_alpha);
		p.setBrush(st::windowBgActive->c);
		p.drawRoundedRect(rect(), radius, radius);
	}
	if (over > 0.) {
		p.setOpacity(_alpha * over);
		p.setBrush(OverBg());
		p.drawRoundedRect(rect(), radius, radius);
	}
	p.setOpacity(_alpha);
	const auto color = _checked
		? st::windowFgActive->c
		: st::mediaviewControlFg->c;
	if (!_text.isEmpty()) {
		p.setFont(st::semiboldFont);
		p.setPen(color);
		p.drawText(rect(), _text, style::al_center);
	} else {
		ActionIcon(_action).paintInCenter(p, rect(), color);
	}
}

// Play
PlayButton::PlayButton(QWidget *parent) : AbstractButton(parent) {
	resize(S(62), S(42));
}

void PlayButton::setPlaying(bool playing) {
	if (_playing == playing) {
		return;
	}
	_playing = playing;
	_shape.start(
		[=] { update(); },
		playing ? 0. : 1.,
		playing ? 1. : 0.,
		kShapeDuration,
		anim::easeOutBack);
}

void PlayButton::onStateChanged(State was, StateChangeSource source) {
	const auto over = isOver();
	if (over != bool(was & StateFlag::Over)) {
		_over.start(
			[=] { update(); },
			over ? 0. : 1.,
			over ? 1. : 0.,
			kOverDuration);
	}
}

void PlayButton::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto over = _over.value(isOver() ? 1. : 0.);
	const auto shape = _shape.value(_playing ? 1. : 0.);
	const auto radius = std::clamp(
		S(21) + (S(14) - S(21)) * shape,
		S(8) * 1.,
		height() / 2.);
	p.setPen(Qt::NoPen);
	p.setBrush(anim::color(
		st::windowBgActive->c,
		st::windowFgActive->c,
		over * 0.08));
	p.drawRoundedRect(rect(), radius, radius);
	const auto &icon = _playing
		? st::mediaviewPauseIcon
		: st::exdViewerPlay;
	icon.paintInCenter(p, rect(), st::windowFgActive->c);
}

// Author
class Panels::Author final : public Ui::RpWidget {
public:
	Author(QWidget *parent, Fn<void(Action)> callback, Fn<void()> activity)
	: RpWidget(parent)
	, _callback(std::move(callback))
	, _activity(std::move(activity)) {
		setMouseTracking(true);
		hide();
	}

	void setState(const State &state) {
		const auto peerChanged = (_peer != state.peer);
		_peer = state.peer;
		_nameText = state.name;
		_date = state.date;
		_nameLink = state.nameLink;
		_dateLink = state.dateLink;
		if (peerChanged) {
			_view = Ui::PeerUserpicView();
			_empty = nullptr;
			_peerLifetime.destroy();
			if (_peer) {
				_peer->loadUserpic();
				_peer->session().downloaderTaskFinished(
				) | rpl::on_next([=] {
					update();
				}, _peerLifetime);
			}
		}
		if (!_peer && !_nameText.isEmpty()) {
			_empty = std::make_unique<Ui::EmptyUserpic>(
				Ui::EmptyUserpic::UserpicColor(0),
				_nameText);
		}
		update();
	}

	void setAlpha(float64 alpha) {
		_alpha = alpha;
		update();
	}

	[[nodiscard]] int wanted(int limit) const {
		const auto name = st::semiboldFont->width(_nameText);
		const auto date = st::normalFont->width(_date);
		const auto full = textLeft() + std::max(name, date) + S(20);
		return std::min(full, limit);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		PaintPanel(p, rect(), _alpha);
		auto hq = PainterHighQualityEnabler(p);
		if (hasUserpic()) {
			const auto size = S(40);
			const auto skip = (height() - size) / 2;
			if (_peer) {
				_peer->paintUserpicLeft(p, _view, skip, skip, width(), size);
			} else {
				_empty->paintCircle(p, skip, skip, width(), size);
			}
		}
		const auto left = textLeft();
		const auto available = width() - left - S(18);
		const auto &name = st::semiboldFont;
		const auto &date = st::normalFont;
		const auto both = !_nameText.isEmpty() && !_date.isEmpty();
		const auto full = both ? (name->height + date->height) : name->height;
		auto top = (height() - full) / 2;
		if (!_nameText.isEmpty()) {
			p.setFont((_over == Action::Profile) ? name->underline() : name);
			p.setPen(st::mediaviewControlFg);
			p.drawText(
				left,
				top + name->ascent,
				name->elided(_nameText, available));
			top += name->height;
		}
		if (!_date.isEmpty()) {
			p.setFont((_over == Action::Message) ? date->underline() : date);
			p.setPen((_over == Action::Message)
				? st::mediaviewControlFg->c
				: SubFg());
			p.drawText(
				left,
				top + date->ascent,
				date->elided(_date, available));
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		_activity();
		setOver(at(e->pos()));
	}

	void leaveEventHook(QEvent *e) override {
		setOver({});
		_activity();
	}

	void mousePressEvent(QMouseEvent *e) override {
		e->accept();
		_pressed = (e->button() == Qt::LeftButton)
			? at(e->pos())
			: std::optional<Action>();
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		e->accept();
		const auto pressed = base::take(_pressed);
		if (pressed && pressed == at(e->pos())) {
			const auto callback = _callback;
			const auto action = *pressed;
			callback(action);
		}
	}

private:
	[[nodiscard]] bool hasUserpic() const {
		return _peer || _empty;
	}

	[[nodiscard]] int textLeft() const {
		return hasUserpic() ? S(6 + 40 + 11) : S(20);
	}

	[[nodiscard]] std::optional<Action> at(QPoint point) const {
		if (!rect().contains(point)) {
			return {};
		}
		const auto lower = !_date.isEmpty()
			&& (_nameText.isEmpty()
				|| (point.x() >= textLeft() && point.y() >= height() / 2));
		if (lower) {
			return _dateLink
				? std::make_optional(Action::Message)
				: std::optional<Action>();
		}
		return _nameLink
			? std::make_optional(Action::Profile)
			: std::optional<Action>();
	}

	void setOver(std::optional<Action> over) {
		if (_over != over) {
			_over = over;
			setCursor(over ? style::cur_pointer : style::cur_default);
			update();
		}
	}

	const Fn<void(Action)> _callback;
	const Fn<void()> _activity;
	PeerData *_peer = nullptr;
	Ui::PeerUserpicView _view;
	std::unique_ptr<Ui::EmptyUserpic> _empty;
	QString _nameText;
	QString _date;
	bool _nameLink = false;
	bool _dateLink = false;
	float64 _alpha = 1.;
	std::optional<Action> _over;
	std::optional<Action> _pressed;
	rpl::lifetime _peerLifetime;

};

// Counter
class Panels::Counter final : public Ui::RpWidget {
public:
	Counter(QWidget *parent, Fn<void(Action)> callback, Fn<void()> activity)
	: RpWidget(parent)
	, _callback(std::move(callback))
	, _activity(std::move(activity)) {
		setMouseTracking(true);
		hide();
	}

	void setState(const State &state) {
		_text = state.counter;
		_link = state.counterLink;
		setCursor(_link ? style::cur_pointer : style::cur_default);
		update();
	}

	void setAlpha(float64 alpha) {
		_alpha = alpha;
		update();
	}

	[[nodiscard]] int wanted(int limit) const {
		return std::min(st::normalFont->width(_text) + S(32), limit);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		PaintPanel(p, rect(), _alpha);
		p.setFont((_link && _over)
			? st::normalFont->underline()
			: st::normalFont);
		p.setPen(st::mediaviewControlFg);
		p.drawText(
			rect(),
			st::normalFont->elided(
				_text,
				width() - S(32),
				Qt::ElideMiddle),
			style::al_center);
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		_activity();
	}

	void enterEventHook(QEnterEvent *e) override {
		_over = true;
		update();
		RpWidget::enterEventHook(e);
	}

	void leaveEventHook(QEvent *e) override {
		_over = false;
		update();
		_activity();
	}

	void mousePressEvent(QMouseEvent *e) override {
		e->accept();
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		e->accept();
		if (_link
			&& e->button() == Qt::LeftButton
			&& rect().contains(e->pos())) {
			const auto callback = _callback;
			callback(Action::Overview);
		}
	}

private:
	const Fn<void(Action)> _callback;
	const Fn<void()> _activity;
	QString _text;
	bool _link = false;
	bool _over = false;
	float64 _alpha = 1.;

};

// Tools
class Panels::Tools final : public Ui::RpWidget {
public:
	Tools(QWidget *parent, Fn<void(Action)> callback, Fn<void()> activity)
	: RpWidget(parent)
	, _activity(std::move(activity)) {
		setMouseTracking(true);
		const auto all = {
			Action::ZoomOut,
			Action::ZoomReset,
			Action::ZoomIn,
			Action::Rotate,
			Action::Recognize,
			Action::Draw,
			Action::Forward,
			Action::Save,
			Action::More,
		};
		for (const auto action : all) {
			const auto button = Ui::CreateChild<Button>(
				this,
				action,
				QSize(S((action == Action::ZoomReset) ? 58 : 40), S(40)));
			button->setClickedCallback([=] { callback(action); });
			button->events(
			) | rpl::on_next([=](not_null<QEvent*> e) {
				if (e->type() == QEvent::MouseMove
					|| e->type() == QEvent::Leave) {
					_activity();
				}
			}, button->lifetime());
			_buttons.push_back(button);
		}
		hide();
	}

	void setState(const State &state) {
		auto left = S(6);
		auto group = 0;
		_dividers.clear();
		for (const auto button : _buttons) {
			const auto action = button->action();
			const auto shown = state.actions.contains(action);
			button->setVisible(shown);
			if (!shown) {
				continue;
			}
			const auto now = (action <= Action::ZoomIn)
				? 1
				: (action <= Action::Draw)
				? 2
				: 3;
			if (group && group != now) {
				_dividers.push_back(left + S(5));
				left += S(11);
			}
			group = now;
			button->move(left, S(6));
			left += button->width() + S(2);
			if (action == Action::ZoomReset) {
				button->setText(state.zoom);
			} else if (action == Action::Recognize) {
				button->setChecked(state.recognized);
			}
		}
		resize(left + S(4), S(52));
		update();
	}

	void setAlpha(float64 alpha) {
		_alpha = alpha;
		for (const auto button : _buttons) {
			button->setAlpha(alpha);
		}
		update();
	}

	void setZoom(const QString &text) {
		for (const auto button : _buttons) {
			if (button->action() == Action::ZoomReset) {
				button->setText(text);
			}
		}
	}

	[[nodiscard]] QRect geometryFor(Action action) const {
		for (const auto button : _buttons) {
			if (button->action() == action) {
				return button->geometry().translated(pos());
			}
		}
		return geometry();
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		PaintPanel(p, rect(), _alpha);
		for (const auto x : _dividers) {
			p.fillRect(
				x,
				(height() - S(22)) / 2,
				std::max(S(1), 1),
				S(22),
				QColor(255, 255, 255, 41));
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		_activity();
	}

	void leaveEventHook(QEvent *e) override {
		_activity();
	}

	void mousePressEvent(QMouseEvent *e) override {
		e->accept();
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		e->accept();
	}

private:
	const Fn<void()> _activity;
	std::vector<not_null<Button*>> _buttons;
	std::vector<int> _dividers;
	float64 _alpha = 1.;

};

// Navigation
class Panels::Nav final : public Ui::RpWidget {
public:
	Nav(QWidget *parent, const style::icon &icon)
	: RpWidget(parent)
	, _icon(icon) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
		resize(S(54), S(54));
		hide();
	}

	void setAlpha(float64 alpha) {
		_alpha = alpha;
		update();
	}

	void setOver(bool over) {
		if (_over != over) {
			_over = over;
			_shown.start(
				[=] { update(); },
				over ? 0. : 1.,
				over ? 1. : 0.,
				kOverDuration);
		}
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto over = _shown.value(_over ? 1. : 0.);
		p.setOpacity(_alpha * (0.72 + 0.28 * over));
		p.setPen(Qt::NoPen);
		p.setBrush(anim::color(PanelBg(), QColor(66, 71, 80, 242), over));
		p.drawEllipse(rect());
		_icon.paintInCenter(p, rect());
	}

private:
	const style::icon &_icon;
	float64 _alpha = 1.;
	bool _over = false;
	Ui::Animations::Simple _shown;

};

// Panels
Panels::Panels(
	not_null<QWidget*> parent,
	Fn<void(Action)> callback,
	Fn<void()> activity)
: _author(std::make_unique<Author>(parent, callback, activity))
, _counter(std::make_unique<Counter>(parent, callback, activity))
, _tools(std::make_unique<Tools>(parent, callback, activity))
, _left(std::make_unique<Nav>(parent, st::exdViewerLeft))
, _right(std::make_unique<Nav>(parent, st::exdViewerRight)) {
}

Panels::~Panels() = default;

void Panels::setState(State state) {
	_state = std::move(state);
	_shown = true;
	_author->setState(_state);
	_counter->setState(_state);
	_tools->setState(_state);
	refresh();
}

void Panels::clear() {
	_state = State();
	_shown = false;
	_author->setState(_state);
	refresh();
}

void Panels::setAlpha(float64 alpha) {
	if (_alpha == alpha) {
		return;
	}
	const auto refreshed = (_alpha > 0.) != (alpha > 0.);
	_alpha = alpha;
	_author->setAlpha(alpha);
	_counter->setAlpha(alpha);
	_tools->setAlpha(alpha);
	_left->setAlpha(alpha);
	_right->setAlpha(alpha);
	if (refreshed) {
		refresh();
	}
}

void Panels::setGeometry(QSize outer, int top, bool titleOnRight) {
	_outer = outer;
	_top = top;
	_titleOnRight = titleOnRight;
	refresh();
}

void Panels::setZoom(const QString &text) {
	if (_state.zoom != text) {
		_state.zoom = text;
		_tools->setZoom(text);
	}
}

void Panels::setNav(bool left, bool right) {
	if (_leftShown != left || _rightShown != right) {
		_leftShown = left;
		_rightShown = right;
		refresh();
	}
}

void Panels::setNavOver(int side) {
	_left->setOver(side < 0);
	_right->setOver(side > 0);
}

void Panels::raise() {
	_left->raise();
	_right->raise();
	_author->raise();
	_counter->raise();
	_tools->raise();
}

void Panels::refresh() {
	const auto shown = _shown && (_alpha > 0.) && !_outer.isEmpty();
	const auto author = shown
		&& (!_state.name.isEmpty() || !_state.date.isEmpty());
	const auto counter = shown && !_state.counter.isEmpty();
	const auto width = _outer.width();
	const auto skip = S(14);
	const auto reserve = S(160);
	const auto counterWidth = counter
		? _counter->wanted(std::max(width / 3, S(80)))
		: 0;
	const auto counterLeft = (width - counterWidth) / 2;
	if (author) {
		const auto left = _titleOnRight ? skip : S(90);
		const auto limit = counter
			? (counterLeft - left - S(12))
			: (width - left - reserve);
		_author->resize(
			_author->wanted(std::clamp(limit, S(56), S(420))),
			S(52));
		_author->move(left, _top + S(12));
	}
	if (counter) {
		_counter->resize(counterWidth, S(34));
		_counter->move(counterLeft, _top + S(18));
	}
	_tools->move(
		(width - _tools->width()) / 2,
		_outer.height() - _tools->height() - S(16));
	const auto navTop = _top + (_outer.height() - _top - S(54)) / 2;
	_left->move(S(16), navTop);
	_right->move(width - S(16) - _right->width(), navTop);
	_left->setVisible(shown && _leftShown);
	_right->setVisible(shown && _rightShown);
	_author->setVisible(author);
	_counter->setVisible(counter);
	_tools->setVisible(shown && _state.tools);
}

int Panels::toolsTop() const {
	return (_shown && _state.tools)
		? (_outer.height() - S(52 + 16))
		: _outer.height();
}

int Panels::headerBottom() const {
	return _top + S(12 + 52);
}

bool Panels::hovered() const {
	const auto under = [](not_null<QWidget*> widget) {
		return widget->isVisible() && widget->underMouse();
	};
	return under(_author.get())
		|| under(_counter.get())
		|| under(_tools.get());
}

bool Panels::contains(QPoint point) const {
	const auto has = [&](not_null<QWidget*> widget) {
		return widget->isVisible() && widget->geometry().contains(point);
	};
	return has(_author.get()) || has(_counter.get()) || has(_tools.get());
}

QRect Panels::geometryFor(Action action) const {
	return _tools->geometryFor(action);
}

} // namespace Exd::Viewer
