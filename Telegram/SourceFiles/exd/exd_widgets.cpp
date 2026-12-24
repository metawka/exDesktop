#include "exd/exd_widgets.h"

#include "exd/exd_plugins.h"
#include "exd/exd_styles.h"
#include "exd/exd_functions.h"
#include "exd/exd_views.h"
#include "exd/exd_protected_texts.h"
#include "core/application.h"
#include "lang/lang_instance.h"
#include "ui/text/text.h"
#include "ui/widgets/scroll_area.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/main_window.h"
#include "mainwindow.h"
#include "data/data_peer.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "base/call_delayed.h"
#include "ui/rp_widget.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/side_bar_button.h"
#include "ui/widgets/menu/menu_action.h"
#include "styles/style_basic.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/fields/masked_input_field.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtGui/QPainter>
#include <QtGui/QPaintEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QGraphicsOpacityEffect>
#include <QtWidgets/QWidget>

#ifndef _MSC_VER
#include <cxxabi.h>
#endif // _MSC_VER

namespace Ui::Text {
void SetTextFilter(Fn<bool(TextWithEntities&)> filter);
} // namespace Ui::Text

namespace Exd::Widgets {
namespace {

constexpr auto kFrameDelay = crl::time(16);
constexpr auto kMaxNodes = 20000;

// Access

template <typename Tag, typename Tag::Type Member>
struct Expose {
	friend typename Tag::Type Get(Tag) {
		return Member;
	}
};

struct SettingsText {
	using Type = void (Ui::SettingsButton::*)(TextWithEntities &&);
	friend Type Get(SettingsText);
};
template struct Expose<SettingsText, &Ui::SettingsButton::setText>;

struct SideBarText {
	using Type = Ui::Text::String Ui::SideBarButton::*;
	friend Type Get(SideBarText);
};
template struct Expose<SideBarText, &Ui::SideBarButton::_text>;

struct MenuText {
	using Type = Ui::Text::String Ui::Menu::Action::*;
	friend Type Get(MenuText);
};
template struct Expose<MenuText, &Ui::Menu::Action::_text>;

struct MenuIcon {
	using Type = const style::icon *Ui::Menu::Action::*;
	friend Type Get(MenuIcon);
};
template struct Expose<MenuIcon, &Ui::Menu::Action::_icon>;

struct MenuIconOver {
	using Type = const style::icon *Ui::Menu::Action::*;
	friend Type Get(MenuIconOver);
};
template struct Expose<MenuIconOver, &Ui::Menu::Action::_iconOver>;

void Replace(Ui::Text::String &was, const QString &text) {
	was.setText(was.style() ? *was.style() : st::defaultTextStyle, text);
}

struct EventAccess : QWidget {
	static bool Send(QWidget *widget, QEvent *e) {
		return (widget->*(&EventAccess::event))(e);
	}
};

// Names

[[nodiscard]] QString ClassName(const QObject *object) {
	static auto cache = base::flat_map<const std::type_info*, QString>();
	const auto &info = typeid(*object);
	const auto i = cache.find(&info);
	if (i != cache.end()) {
		return i->second;
	}
#ifdef _MSC_VER
	auto name = QString::fromLatin1(info.name());
	name.remove(u"class "_q).remove(u"struct "_q).remove(
		u"`anonymous namespace'::"_q);
#else // _MSC_VER
	auto status = 0;
	const auto raw = abi::__cxa_demangle(info.name(), nullptr, nullptr, &status);
	auto name = QString::fromLatin1(raw ? raw : info.name());
	std::free(raw);
	name.remove(u"(anonymous namespace)::"_q);
#endif // _MSC_VER
	return cache.emplace(&info, name).first->second;
}

[[nodiscard]] bool Private(const QString &name) {
	return name.contains(u"Passcode"_q)
		|| name.contains(u"PasswordInput"_q)
		|| name.contains(u"LockWidget"_q)
		|| name.contains(u"Payments::"_q)
		|| name.contains(u"Wallet"_q)
		|| name.contains(u"Intro::"_q);
}

[[nodiscard]] bool Protected(QWidget *widget) {
	for (auto i = widget; i; i = i->parentWidget()) {
		if (i->property("exdProtected").toBool() || Private(ClassName(i))) {
			return true;
		}
		for (const auto child : i->children()) {
			if (child->isWidgetType()
				&& child->property("exdProtected").toBool()) {
				return true;
			}
		}
	}
	return false;
}

[[nodiscard]] QString TextOf(QWidget *widget) {
	if (const auto label = dynamic_cast<Ui::FlatLabel*>(widget)) {
		return label->accessibilityName();
	} else if (const auto field = dynamic_cast<Ui::InputField*>(widget)) {
		return field->getLastText();
	} else if (const auto line = dynamic_cast<Ui::MaskedInputField*>(widget)) {
		return line->getLastText();
	} else if (const auto rp = dynamic_cast<Ui::RpWidget*>(widget)) {
		return rp->accessibilityName();
	}
	return widget->accessibleName();
}

[[nodiscard]] bool PrivateText(QWidget *widget) {
	if (dynamic_cast<Ui::AbstractButton*>(widget)
		|| dynamic_cast<Ui::Menu::ItemBase*>(widget)) {
		return false;
	} else if (dynamic_cast<Ui::InputField*>(widget)
		|| dynamic_cast<Ui::MaskedInputField*>(widget)) {
		return true;
	} else if (dynamic_cast<Ui::FlatLabel*>(widget)) {
		for (auto i = widget->parentWidget(); i; i = i->parentWidget()) {
			if (ClassName(i).startsWith(u"Settings::"_q)) {
				return false;
			}
		}
	}
	return !TextOf(widget).isEmpty();
}

// Registry

struct Rule;

struct Changes {
	QString owner;
	QJsonObject props;
	QPointer<QWidget> inserted;
};

struct Watch {
	QString owner;
	int64 token = 0;
	QStringList events;
};

struct Paint {
	QString owner;
	int64 token = 0;
	QString mode;
	bool dynamic = false;
	QJsonArray ops;
	QSize size;
	crl::time asked = 0;
};

class Guard;

base::flat_map<int64, QPointer<QWidget>> ById;
int64 LastId = 0;

[[nodiscard]] int64 IdOf(QWidget *widget) {
	const auto was = widget->property("exdWidgetId").toLongLong();
	if (was) {
		return was;
	}
	const auto id = ++LastId;
	widget->setProperty("exdWidgetId", qlonglong(id));
	ById.emplace(id, widget);
	QObject::connect(widget, &QObject::destroyed, [=] {
		ById.remove(id);
	});
	return id;
}

[[nodiscard]] QWidget *ByIdFind(int64 id) {
	const auto i = ById.find(id);
	return (i != ById.end()) ? i->second.data() : nullptr;
}

[[nodiscard]] QJsonObject EventJson(QWidget *widget, QEvent *e);

class Guard final : public QObject {
public:
	explicit Guard(QWidget *widget)
	: QObject(widget)
	, _widget(widget) {
		widget->installEventFilter(this);
	}

	void change(const QString &owner, const QJsonObject &props);
	void watch(Watch value);
	void paint(Paint value);
	void forget(const QString &owner);
	void forgetToken(int64 token);
	void setOps(int64 token, const QJsonArray &ops);
	[[nodiscard]] bool empty() const {
		return _changes.empty() && _watches.empty() && _paints.empty();
	}

protected:
	bool eventFilter(QObject *object, QEvent *e) override;

private:
	struct Original {
		std::optional<QRect> geometry;
		std::optional<bool> hidden;
		std::optional<bool> enabled;
		std::optional<QString> text;
		std::optional<QString> tooltip;
	};

	[[nodiscard]] QJsonValue find(const QString &key) const;
	void apply();
	void restore();
	[[nodiscard]] bool paintEvent(QPaintEvent *e);

	const not_null<QWidget*> _widget;
	std::vector<Changes> _changes;
	std::vector<Watch> _watches;
	std::vector<Paint> _paints;
	Original _original;
	QPointer<QGraphicsOpacityEffect> _opacity;
	bool _iconSet = false;
	bool _colorSet = false;
	bool _applying = false;
	bool _painting = false;

};

base::flat_map<not_null<QWidget*>, Guard*> Guards;

[[nodiscard]] not_null<Guard*> GuardFor(not_null<QWidget*> widget) {
	const auto i = Guards.find(widget);
	if (i != Guards.end()) {
		return i->second;
	}
	const auto result = new Guard(widget);
	Guards.emplace(widget, result);
	QObject::connect(result, &QObject::destroyed, [=] {
		Guards.remove(widget);
	});
	return result;
}

QJsonValue Guard::find(const QString &key) const {
	for (auto i = _changes.rbegin(); i != _changes.rend(); ++i) {
		const auto j = i->props.constFind(key);
		if (j != i->props.constEnd()) {
			return j.value();
		}
	}
	return QJsonValue(QJsonValue::Undefined);
}

[[nodiscard]] bool SetTextColor(
		QWidget *widget,
		std::optional<QColor> color) {
	if (const auto label = dynamic_cast<Ui::FlatLabel*>(widget)) {
		if (!color || color->isValid()) {
			label->setTextColorOverride(color);
			return true;
		}
	} else if (const auto link = dynamic_cast<Ui::LinkButton*>(widget)) {
		link->setColorOverride(color);
		return true;
	} else if (const auto flat = dynamic_cast<Ui::FlatButton*>(widget)) {
		flat->setColorOverride(color);
		return true;
	} else if (const auto round = dynamic_cast<Ui::RoundButton*>(widget)) {
		round->setTextFgOverride(color);
		return true;
	} else if (const auto icon = dynamic_cast<Ui::IconButton*>(widget)) {
		icon->setIconColorOverride(color);
		return true;
	} else if (const auto row = dynamic_cast<Ui::SettingsButton*>(widget)) {
		row->setColorOverride(color);
		return true;
	}
	return false;
}

[[nodiscard]] bool SetText(QWidget *widget, const QString &text) {
	if (const auto label = dynamic_cast<Ui::FlatLabel*>(widget)) {
		label->setText(text);
	} else if (const auto label = dynamic_cast<Ui::LabelSimple*>(widget)) {
		label->setText(text);
	} else if (const auto line = dynamic_cast<Ui::MaskedInputField*>(widget)) {
		line->setText(text);
	} else if (const auto round = dynamic_cast<Ui::RoundButton*>(widget)) {
		round->setText(rpl::single(text));
	} else if (const auto row = dynamic_cast<Ui::SettingsButton*>(widget)) {
		(row->*Get(SettingsText()))(TextWithEntities{ text });
		row->update();
	} else if (const auto side = dynamic_cast<Ui::SideBarButton*>(widget)) {
		Replace(side->*Get(SideBarText()), text);
		side->update();
	} else if (const auto action = dynamic_cast<Ui::Menu::Action*>(widget)) {
		Replace(action->*Get(MenuText()), text);
		action->update();
	} else if (const auto flat = dynamic_cast<Ui::FlatButton*>(widget)) {
		flat->setText(text);
	} else if (const auto link = dynamic_cast<Ui::LinkButton*>(widget)) {
		link->setText(text);
	} else if (const auto check = dynamic_cast<Ui::Checkbox*>(widget)) {
		check->setText(text);
	} else if (const auto field = dynamic_cast<Ui::InputField*>(widget)) {
		field->setText(text);
	} else {
		return false;
	}
	return true;
}

class RowIcon final : public QObject {
public:
	RowIcon(QWidget *holder, const style::icon *icon)
	: QObject(holder)
	, _holder(holder)
	, _icon(icon) {
		holder->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *object, QEvent *e) override {
		if (object != _holder || e->type() != QEvent::Paint) {
			return false;
		}
		auto p = QPainter(_holder);
		_icon->paintInCenter(p, _holder->rect());
		return true;
	}

private:
	QWidget * const _holder;
	const style::icon * const _icon;

};

[[nodiscard]] bool SetIcon(QWidget *widget, const style::icon *icon) {
	if (const auto button = dynamic_cast<Ui::IconButton*>(widget)) {
		button->setIconOverride(icon, icon);
	} else if (const auto round = dynamic_cast<Ui::RoundButton*>(widget)) {
		round->setIconOverride(icon);
	} else if (const auto side = dynamic_cast<Ui::SideBarButton*>(widget)) {
		side->setIconOverride(icon, icon);
	} else if (const auto action = dynamic_cast<Ui::Menu::Action*>(widget)) {
		const auto was = widget->property("exdMenuIcon").value<void*>();
		const auto wasOver = widget->property("exdMenuIconOver").value<void*>();
		if (icon && !widget->property("exdMenuIconSaved").toBool()) {
			widget->setProperty("exdMenuIconSaved", true);
			widget->setProperty("exdMenuIcon", QVariant::fromValue(
				(void*)(action->*Get(MenuIcon()))));
			widget->setProperty("exdMenuIconOver", QVariant::fromValue(
				(void*)(action->*Get(MenuIconOver()))));
		}
		action->*Get(MenuIcon()) = icon
			? icon
			: static_cast<const style::icon*>(was);
		action->*Get(MenuIconOver()) = icon
			? icon
			: static_cast<const style::icon*>(wasOver);
		if (!icon) {
			widget->setProperty("exdMenuIconSaved", false);
		}
		action->update();
	} else if (dynamic_cast<Ui::SettingsButton*>(widget)) {
		for (const auto child : widget->children()) {
			const auto holder = child->isWidgetType()
				? static_cast<QWidget*>(child)
				: nullptr;
			if (!holder
				|| !holder->testAttribute(Qt::WA_TransparentForMouseEvents)
				|| holder->width() > holder->parentWidget()->height()
				|| ClassName(holder) != u"Ui::RpWidget"_q) {
				continue;
			}
			const auto name = u"exdRowIcon"_q;
			delete holder->findChild<QObject*>(name, Qt::FindDirectChildrenOnly);
			if (icon) {
				const auto filter = new RowIcon(holder, icon);
				filter->setObjectName(name);
			}
			holder->update();
			return true;
		}
		return false;
	} else {
		return false;
	}
	return true;
}

void Guard::apply() {
	if (_applying) {
		return;
	}
	_applying = true;
	const auto geometry = [&] {
		auto result = _original.geometry.value_or(_widget->geometry());
		const auto x = find(u"x"_q);
		const auto y = find(u"y"_q);
		const auto width = find(u"width"_q);
		const auto height = find(u"height"_q);
		const auto dx = find(u"dx"_q);
		const auto dy = find(u"dy"_q);
		if (!x.isUndefined()) {
			result.moveLeft(x.toInt());
		}
		if (!y.isUndefined()) {
			result.moveTop(y.toInt());
		}
		result.translate(dx.toInt(0), dy.toInt(0));
		if (!width.isUndefined()) {
			result.setWidth(std::max(width.toInt(), 0));
		}
		if (!height.isUndefined()) {
			result.setHeight(std::max(height.toInt(), 0));
		}
		return result;
	};
	const auto moves = ranges::any_of(_changes, [](const Changes &change) {
		return ranges::any_of(
			std::array{ u"x"_q, u"y"_q, u"width"_q, u"height"_q, u"dx"_q, u"dy"_q },
			[&](const QString &key) { return change.props.contains(key); });
	});
	if (moves) {
		if (!_original.geometry) {
			_original.geometry = _widget->geometry();
		}
		_widget->setGeometry(geometry());
	} else if (const auto was = base::take(_original.geometry)) {
		_widget->setGeometry(*was);
	}
	if (const auto visible = find(u"visible"_q); !visible.isUndefined()) {
		if (!_original.hidden) {
			_original.hidden = _widget->isHidden();
		}
		_widget->setVisible(visible.toBool());
	} else if (const auto was = base::take(_original.hidden)) {
		_widget->setVisible(!*was);
	}
	if (const auto enabled = find(u"enabled"_q); !enabled.isUndefined()) {
		if (!_original.enabled) {
			_original.enabled = _widget->isEnabled();
		}
		_widget->setEnabled(enabled.toBool());
	} else if (const auto was = base::take(_original.enabled)) {
		_widget->setEnabled(*was);
	}
	if (const auto text = find(u"text"_q); !text.isUndefined()) {
		if (!_original.text) {
			_original.text = TextOf(_widget);
		}
		[[maybe_unused]] const auto done = SetText(_widget, text.toString());
	} else if (const auto was = base::take(_original.text)) {
		[[maybe_unused]] const auto done = SetText(_widget, *was);
	}
	if (const auto tooltip = find(u"tooltip"_q); !tooltip.isUndefined()) {
		if (!_original.tooltip) {
			_original.tooltip = _widget->toolTip();
		}
		_widget->setToolTip(tooltip.toString());
	} else if (const auto was = base::take(_original.tooltip)) {
		_widget->setToolTip(*was);
	}
	if (const auto icon = find(u"icon"_q); icon.isObject()) {
		if (const auto made = Exd::Styles::MakeIcon(icon.toObject())) {
			_iconSet = SetIcon(_widget, made);
		}
	} else if (base::take(_iconSet)) {
		[[maybe_unused]] const auto done = SetIcon(_widget, nullptr);
	}
	if (const auto color = find(u"color"_q); !color.isUndefined()) {
		_colorSet = SetTextColor(_widget, QColor(color.toString()));
	} else if (base::take(_colorSet)) {
		[[maybe_unused]] const auto done = SetTextColor(_widget, std::nullopt);
	}
	if (const auto field = dynamic_cast<Ui::InputField*>(_widget.get())) {
		if (const auto hint = find(u"placeholder"_q); !hint.isUndefined()) {
			field->setPlaceholder(rpl::single(hint.toString()));
		}
	}
	if (const auto opacity = find(u"opacity"_q); !opacity.isUndefined()) {
		if (!_opacity && !_widget->graphicsEffect()) {
			_opacity = new QGraphicsOpacityEffect(_widget);
			_widget->setGraphicsEffect(_opacity);
		}
		if (_opacity) {
			_opacity->setOpacity(std::clamp(opacity.toDouble(1.), 0., 1.));
		}
	} else if (_opacity) {
		_widget->setGraphicsEffect(nullptr);
	}
	_applying = false;
	_widget->update();
}

void Guard::change(const QString &owner, const QJsonObject &props) {
	auto i = ranges::find(_changes, owner, &Changes::owner);
	if (i == end(_changes)) {
		_changes.push_back({ .owner = owner });
		i = end(_changes) - 1;
	}
	for (auto j = props.constBegin(); j != props.constEnd(); ++j) {
		if (j.value().isNull()) {
			i->props.remove(j.key());
		} else {
			i->props.insert(j.key(), j.value());
		}
	}
	if (i->props.isEmpty()) {
		_changes.erase(i);
	}
	apply();
}

void Guard::watch(Watch value) {
	if (value.events.contains(u"hover"_q)) {
		_widget->setMouseTracking(true);
	}
	_watches.push_back(std::move(value));
}

void Guard::paint(Paint value) {
	_paints.push_back(std::move(value));
	_widget->update();
}

void Guard::setOps(int64 token, const QJsonArray &ops) {
	const auto i = ranges::find(_paints, token, &Paint::token);
	if (i != end(_paints)) {
		i->ops = ops;
		_widget->update();
	}
}

void Guard::forgetToken(int64 token) {
	_watches.erase(
		ranges::remove(_watches, token, &Watch::token),
		end(_watches));
	_paints.erase(
		ranges::remove(_paints, token, &Paint::token),
		end(_paints));
	_widget->update();
}

void Guard::forget(const QString &owner) {
	_changes.erase(
		ranges::remove(_changes, owner, &Changes::owner),
		end(_changes));
	_watches.erase(
		ranges::remove(_watches, owner, &Watch::owner),
		end(_watches));
	_paints.erase(
		ranges::remove(_paints, owner, &Paint::owner),
		end(_paints));
	apply();
}

[[nodiscard]] QString EventName(QEvent::Type type) {
	switch (type) {
	case QEvent::MouseButtonPress: return u"press"_q;
	case QEvent::MouseButtonRelease: return u"release"_q;
	case QEvent::MouseButtonDblClick: return u"double"_q;
	case QEvent::MouseMove: return u"move"_q;
	case QEvent::Wheel: return u"wheel"_q;
	case QEvent::KeyPress: return u"key"_q;
	case QEvent::KeyRelease: return u"key_up"_q;
	case QEvent::Enter: return u"enter"_q;
	case QEvent::Leave: return u"leave"_q;
	case QEvent::Show: return u"show"_q;
	case QEvent::Hide: return u"hide"_q;
	case QEvent::Resize: return u"resize"_q;
	case QEvent::Move: return u"moved"_q;
	case QEvent::FocusIn: return u"focus"_q;
	case QEvent::FocusOut: return u"blur"_q;
	case QEvent::ContextMenu: return u"context"_q;
	default: return QString();
	}
}

QJsonObject EventJson(QWidget *widget, QEvent *e) {
	auto result = QJsonObject{
		{ u"event"_q, EventName(e->type()) },
		{ u"id"_q, double(IdOf(widget)) },
		{ u"width"_q, widget->width() },
		{ u"height"_q, widget->height() },
	};
	if (const auto mouse = dynamic_cast<QMouseEvent*>(e)) {
		result.insert(u"x"_q, mouse->position().x());
		result.insert(u"y"_q, mouse->position().y());
		result.insert(u"button"_q, int(mouse->button()));
		result.insert(u"modifiers"_q, int(mouse->modifiers()));
	} else if (const auto wheel = dynamic_cast<QWheelEvent*>(e)) {
		result.insert(u"x"_q, wheel->position().x());
		result.insert(u"y"_q, wheel->position().y());
		result.insert(u"delta"_q, wheel->angleDelta().y());
		result.insert(u"modifiers"_q, int(wheel->modifiers()));
	} else if (const auto key = dynamic_cast<QKeyEvent*>(e)) {
		result.insert(u"key"_q, key->key());
		result.insert(u"text"_q, key->text());
		result.insert(u"modifiers"_q, int(key->modifiers()));
	}
	return result;
}

[[nodiscard]] QJsonArray RequestOps(int64 token, const QJsonObject &data) {
	auto args = data;
	args.insert(u"type"_q, u"widget_paint"_q);
	args.insert(u"token"_q, double(token));
	return Exd::Plugins::Call(u"event"_q, args).toArray();
}

bool Guard::paintEvent(QPaintEvent *e) {
	const auto draw = [&](const QString &mode) {
		for (auto &paint : _paints) {
			if (paint.mode != mode) {
				continue;
			}
			if (const auto now = crl::now(); paint.dynamic
				&& (paint.size != _widget->size()
					|| now - paint.asked >= kFrameDelay)) {
				const auto token = paint.token;
				const auto fresh = RequestOps(token, {
					{ u"id"_q, double(IdOf(_widget)) },
					{ u"width"_q, _widget->width() },
					{ u"height"_q, _widget->height() },
				});
				const auto i = ranges::find(_paints, token, &Paint::token);
				if (i == end(_paints)) {
					return;
				}
				i->ops = fresh;
				i->size = _widget->size();
				i->asked = now;
			}
			const auto ops = paint.ops;
			auto p = QPainter(_widget);
			p.setClipRegion(e->region());
			p.setRenderHint(QPainter::Antialiasing);
			Exd::Views::Paint(p, ops);
		}
	};
	const auto replaced = ranges::contains(_paints, u"replace"_q, &Paint::mode);
	_painting = true;
	draw(u"before"_q);
	if (replaced) {
		draw(u"replace"_q);
	} else {
		EventAccess::Send(_widget, e);
	}
	draw(u"after"_q);
	_painting = false;
	return true;
}

bool Guard::eventFilter(QObject *object, QEvent *e) {
	if (object != _widget.get()) {
		return false;
	}
	const auto type = e->type();
	if (type == QEvent::Paint) {
		return (!_paints.empty() && !_painting)
			? paintEvent(static_cast<QPaintEvent*>(e))
			: false;
	}
	if (!_applying) {
		if (type == QEvent::Move || type == QEvent::Resize) {
			if (_original.geometry) {
				_original.geometry = _widget->geometry();
				apply();
			}
		} else if (type == QEvent::Show || type == QEvent::Hide) {
			if (_original.hidden && !e->spontaneous()) {
				const auto wanted = find(u"visible"_q).toBool();
				_original.hidden = (type == QEvent::Hide);
				if (wanted == (type == QEvent::Hide)) {
					InvokeQueued(this, [=] { apply(); });
				}
			}
		}
	}
	if (_watches.empty()) {
		return false;
	}
	const auto name = EventName(type);
	if (name.isEmpty()) {
		return false;
	}
	auto stop = false;
	const auto guard = QPointer<QObject>(this);
	for (const auto &watch : base::duplicate(_watches)) {
		if (!watch.events.contains(name)
			&& !(name == u"move"_q && watch.events.contains(u"hover"_q))) {
			continue;
		}
		auto data = EventJson(_widget, e);
		data.insert(u"type"_q, u"widget_event"_q);
		data.insert(u"token"_q, double(watch.token));
		stop = Exd::Plugins::Call(u"event"_q, data).toBool() || stop;
		if (!guard) {
			return true;
		}
	}
	return stop;
}

// Search

[[nodiscard]] QJsonObject Describe(QWidget *widget) {
	const auto parent = widget->parentWidget();
	const auto position = widget->mapToGlobal(QPoint());
	auto result = QJsonObject{
		{ u"id"_q, double(IdOf(widget)) },
		{ u"class"_q, ClassName(widget) },
		{ u"name"_q, widget->objectName() },
		{ u"x"_q, widget->x() },
		{ u"y"_q, widget->y() },
		{ u"width"_q, widget->width() },
		{ u"height"_q, widget->height() },
		{ u"global_x"_q, position.x() },
		{ u"global_y"_q, position.y() },
		{ u"visible"_q, widget->isVisible() },
		{ u"enabled"_q, widget->isEnabled() },
		{ u"window"_q, widget->isWindow() },
	};
	if (parent) {
		result.insert(u"parent"_q, double(IdOf(parent)));
	}
	if (PrivateText(widget)) {
		result.insert(u"private"_q, true);
	} else {
		result.insert(u"text"_q, TextOf(widget));
	}
	return result;
}

[[nodiscard]] QList<QWidget*> ChildrenOf(QWidget *widget) {
	auto result = QList<QWidget*>();
	for (const auto child : widget->children()) {
		if (child->isWidgetType()) {
			result.push_back(static_cast<QWidget*>(child));
		}
	}
	return result;
}

struct Query {
	QRegularExpression type;
	QRegularExpression text;
	QString name;
	std::vector<QRegularExpression> inside;
	std::optional<bool> visible;
	int index = -1;
	int limit = 0;
	bool read = true;
};

[[nodiscard]] QRegularExpression Pattern(const QString &text) {
	return QRegularExpression(u"^(?:"_q + text + u")$"_q);
}

[[nodiscard]] Query ParseQuery(const QJsonObject &command) {
	const auto data = command.value(u"query"_q).toObject();
	auto result = Query();
	result.read = command.value(u"read"_q).toBool(true);
	if (const auto type = data.value(u"class"_q).toString(); !type.isEmpty()) {
		result.type = Pattern(u"(?:.*::)?"_q + type);
	}
	if (const auto text = data.value(u"text"_q); text.isString()) {
		result.text = Pattern(text.toString());
	}
	result.name = data.value(u"name"_q).toString();
	for (const auto &value : data.value(u"inside"_q).toArray()) {
		result.inside.push_back(Pattern(u"(?:.*::)?"_q + value.toString()));
	}
	if (const auto visible = data.value(u"visible"_q); visible.isBool()) {
		result.visible = visible.toBool();
	}
	result.index = data.value(u"index"_q).toInt(-1);
	result.limit = data.value(u"limit"_q).toInt(0);
	return result;
}

[[nodiscard]] bool Matches(QWidget *widget, const Query &query) {
	if (!query.type.pattern().isEmpty()
		&& !query.type.match(ClassName(widget)).hasMatch()) {
		return false;
	} else if (!query.name.isEmpty() && widget->objectName() != query.name) {
		return false;
	} else if (query.visible && widget->isVisible() != *query.visible) {
		return false;
	} else if (!query.text.pattern().isEmpty()
		&& ((!query.read && PrivateText(widget))
			|| !query.text.match(TextOf(widget)).hasMatch())) {
		return false;
	}
	auto parent = widget->parentWidget();
	for (auto i = query.inside.rbegin(); i != query.inside.rend(); ++i) {
		while (parent && !i->match(ClassName(parent)).hasMatch()) {
			parent = parent->parentWidget();
		}
		if (!parent) {
			return false;
		}
		parent = parent->parentWidget();
	}
	if (query.index >= 0) {
		const auto owner = widget->parentWidget();
		auto position = 0;
		for (const auto child : owner ? ChildrenOf(owner) : QList<QWidget*>()) {
			if (child == widget) {
				return (position == query.index);
			} else if (query.type.pattern().isEmpty()
				|| query.type.match(ClassName(child)).hasMatch()) {
				++position;
			}
		}
		return false;
	}
	return true;
}

[[nodiscard]] std::vector<QWidget*> FindAll(
		const Query &query,
		QWidget *root = nullptr) {
	auto result = std::vector<QWidget*>();
	auto queue = std::deque<QWidget*>();
	if (root) {
		queue.push_back(root);
	} else {
		for (const auto widget : QApplication::topLevelWidgets()) {
			queue.push_back(widget);
		}
	}
	auto seen = 0;
	while (!queue.empty() && ++seen < kMaxNodes) {
		const auto widget = queue.front();
		queue.pop_front();
		if (widget != root
			&& Matches(widget, query)
			&& !Protected(widget)) {
			result.push_back(widget);
			if (query.limit > 0 && int(result.size()) >= query.limit) {
				break;
			}
		}
		for (const auto child : ChildrenOf(widget)) {
			queue.push_back(child);
		}
	}
	return result;
}

[[nodiscard]] QJsonObject Tree(QWidget *widget, int depth, int &left) {
	auto result = Describe(widget);
	if (depth > 0) {
		auto list = QJsonArray();
		for (const auto child : ChildrenOf(widget)) {
			if (--left <= 0) {
				break;
			} else if (Protected(child)) {
				continue;
			}
			list.push_back(Tree(child, depth - 1, left));
		}
		result.insert(u"children"_q, list);
	}
	return result;
}

// Rules

struct Rule {
	QString owner;
	int64 token = 0;
	Query query;
	QJsonObject props;
	bool notify = false;
};

std::vector<Rule> Rules;
std::vector<Changes> Inserted;

void ApplyRule(const Rule &rule, QWidget *widget) {
	if (!rule.props.isEmpty()) {
		GuardFor(widget)->change(rule.owner, rule.props);
	}
	if (rule.notify) {
		auto data = Describe(widget);
		data.insert(u"type"_q, u"widget_event"_q);
		data.insert(u"event"_q, u"found"_q);
		data.insert(u"token"_q, double(rule.token));
		Exd::Plugins::Call(u"event"_q, data);
	}
}

class Spy final : public QObject {
public:
	bool eventFilter(QObject *object, QEvent *e) override {
		if (e->type() == QEvent::Show && object->isWidgetType()) {
			const auto widget = static_cast<QWidget*>(object);
			if (!widget->property("exdRulesSeen").toBool()) {
				widget->setProperty("exdRulesSeen", true);
				InvokeQueued(widget, [=] { check(widget); });
			}
		}
		return false;
	}

	void check(QWidget *widget) {
		const auto guard = QPointer<QWidget>(widget);
		for (const auto &rule : base::duplicate(Rules)) {
			if (guard && Matches(widget, rule.query) && !Protected(widget)) {
				ApplyRule(rule, widget);
			}
		}
	}

};

Spy *RulesSpy = nullptr;

void RefreshSpy() {
	if (Rules.empty()) {
		if (RulesSpy) {
			qApp->removeEventFilter(RulesSpy);
			delete base::take(RulesSpy);
		}
	} else if (!RulesSpy) {
		RulesSpy = new Spy();
		qApp->installEventFilter(RulesSpy);
	}
}

// Rows

struct RowPaint {
	QString owner;
	int64 token = 0;
	QByteArray kind;
	QJsonObject match;
	QString mode;
	bool dynamic = false;
	QJsonArray ops;
	base::flat_map<QByteArray, QJsonArray> cache;
};

std::vector<RowPaint> RowPaints;

[[nodiscard]] bool RowMatches(const RowPaint &row, const QJsonObject &key) {
	for (auto i = row.match.constBegin(); i != row.match.constEnd(); ++i) {
		if (key.value(i.key()) != i.value()) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] bool PaintRows(
		const char *kind,
		const QJsonObject &key,
		QPainter &p,
		QRect rect,
		bool before) {
	auto replaced = false;
	for (auto &row : RowPaints) {
		if (row.kind != kind
			|| (row.mode == u"after"_q) == before
			|| !RowMatches(row, key)) {
			continue;
		}
		auto ops = row.ops;
		if (row.dynamic) {
			auto data = key;
			data.insert(u"width"_q, rect.width());
			data.insert(u"height"_q, rect.height());
			data.insert(u"kind"_q, QString::fromLatin1(kind));
			const auto cacheKey = QJsonDocument(data).toJson(
				QJsonDocument::Compact);
			const auto i = row.cache.find(cacheKey);
			if (i != row.cache.end()) {
				ops = i->second;
			} else {
				ops = RequestOps(row.token, data);
				if (row.cache.size() > 2000) {
					row.cache.clear();
				}
				row.cache.emplace(cacheKey, ops);
			}
		}
		p.save();
		p.translate(rect.topLeft());
		p.setClipRect(QRect(QPoint(), rect.size()), Qt::IntersectClip);
		p.setRenderHint(QPainter::Antialiasing);
		Exd::Views::Paint(p, ops);
		p.restore();
		replaced = replaced || (row.mode == u"replace"_q);
	}
	return replaced;
}

void UpdateNow() {
	for (const auto widget : QApplication::topLevelWidgets()) {
		if (!widget->isVisible()) {
			continue;
		}
		widget->update();
		for (const auto child : widget->findChildren<QWidget*>()) {
			child->update();
		}
	}
}

void UpdateAll() {
	static auto scheduled = false;
	if (scheduled) {
		return;
	}
	scheduled = true;
	base::call_delayed(kFrameDelay, qApp, [] {
		scheduled = false;
		UpdateNow();
	});
}

// Parts

struct PartRule {
	QString owner;
	int64 token = 0;
	QByteArray part;
	QJsonObject match;
	QJsonObject props;
	bool dynamic = false;
	bool read = false;
	base::flat_map<QByteArray, QJsonObject> cache;
};

std::vector<PartRule> PartRules;

// Texts

struct TextRule {
	QString owner;
	int64 token = 0;
	QString mode;
	QString find;
	QRegularExpression pattern;
	QString value;
};

struct LangRule {
	QString owner;
	int64 token = 0;
	QByteArray key;
	QByteArray value;
};

std::vector<TextRule> TextRules;
std::vector<LangRule> LangRules;

[[nodiscard]] bool ProtectedKey(const QByteArray &key) {
	static const auto keys = [] {
		auto result = base::flat_set<QByteArray>();
		for (const auto key : kExdProtectedTexts) {
			result.emplace(key);
		}
		return result;
	}();
	return keys.contains(key);
}

[[nodiscard]] const base::flat_set<QString> &ProtectedTexts() {
	static auto result = base::flat_set<QString>();
	static auto language = QString();
	if (result.empty() || language != Lang::GetInstance().id()) {
		language = Lang::GetInstance().id();
		result.clear();
		for (const auto key : kExdProtectedTexts) {
			const auto index = Lang::FindKey(QString::fromLatin1(key));
			if (index >= 0) {
				result.emplace(Lang::ShownValue(index));
			}
		}
	}
	return result;
}

[[nodiscard]] bool ApplyTextRules(TextWithEntities &text) {
	if (text.text.isEmpty()
		|| text.text.size() > 4096
		|| ProtectedTexts().contains(text.text)) {
		return false;
	}
	auto changed = false;
	for (const auto &rule : TextRules) {
		if (rule.mode == u"equal"_q) {
			if (text.text == rule.find) {
				text = { rule.value };
				changed = true;
			}
		} else if (rule.mode == u"regex"_q) {
			auto now = text.text;
			now.replace(rule.pattern, rule.value);
			if (now != text.text) {
				text = { now };
				changed = true;
			}
		} else if (text.text.contains(rule.find)) {
			auto now = text.text;
			text = { now.replace(rule.find, rule.value) };
			changed = true;
		}
	}
	return changed;
}

void ApplyTexts() {
	auto values = std::map<QByteArray, QByteArray>();
	for (const auto &rule : LangRules) {
		values[rule.key] = rule.value;
	}
	Lang::SetOverrides(values);
	Ui::Text::SetTextFilter(TextRules.empty()
		? Fn<bool(TextWithEntities&)>()
		: ApplyTextRules);
	Lang::GetInstance().notifyUpdated();
	Exd::Plugins::RefreshInterface();
}

// Docks

struct Dock {
	QString owner;
	QString side;
	int size = 0;
	QPointer<QWidget> widget;
};

std::vector<Dock> Docks;

void RelayoutDocks() {
	static auto scheduled = false;
	if (scheduled) {
		return;
	}
	scheduled = true;
	base::call_delayed(0, qApp, [] {
		scheduled = false;
		if (const auto window = Core::App().activePrimaryWindow()) {
			window->widget()->exdRelayout();
		}
	});
}

[[nodiscard]] QWidget *AddDock(const QString &owner, const QJsonObject &data) {
	const auto window = Core::App().activePrimaryWindow();
	const auto body = window ? window->widget()->body().get() : nullptr;
	if (!body) {
		return nullptr;
	}
	const auto child = Exd::Views::Build(
		data.value(u"view"_q).toObject(),
		body);
	if (!child) {
		return nullptr;
	}
	Docks.push_back({
		.owner = owner,
		.side = data.value(u"side"_q).toString(),
		.size = std::clamp(data.value(u"size"_q).toInt(240), 1, 900),
		.widget = child,
	});
	child->setAutoFillBackground(true);
	const auto paint = [=] {
		auto palette = child->palette();
		palette.setColor(QPalette::Window, st::windowBg->c);
		child->setPalette(palette);
	};
	paint();
	style::PaletteChanged() | rpl::on_next(
		crl::guard(child, paint),
		static_cast<Ui::RpWidget*>(body)->lifetime());
	QObject::connect(child, &QObject::destroyed, qApp, [] { RelayoutDocks(); });
	child->show();
	RelayoutDocks();
	return child;
}

[[nodiscard]] QWidget *InsertRow(
		not_null<Ui::VerticalLayout*> layout,
		const QJsonObject &data) {
	auto holder = object_ptr<Ui::RpWidget>(layout);
	const auto raw = holder.data();
	const auto child = Exd::Views::Build(
		data.value(u"view"_q).toObject(),
		raw);
	if (!child) {
		return nullptr;
	}
	const auto fixed = data.value(u"height"_q).toInt();
	raw->widthValue() | rpl::on_next([=](int width) {
		if (width <= 0) {
			return;
		}
		const auto natural = child->hasHeightForWidth()
			? child->heightForWidth(width)
			: child->sizeHint().height();
		const auto height = std::max(fixed > 0 ? fixed : natural, 1);
		child->setGeometry(0, 0, width, height);
		raw->resize(width, height);
	}, raw->lifetime());
	const auto index = std::clamp(
		data.value(u"index"_q).toInt(layout->count()),
		0,
		layout->count());
	layout->insert(index, std::move(holder));
	child->show();
	raw->show();
	raw->resizeToWidth(layout->width());
	return raw;
}

[[nodiscard]] bool CanColor(QWidget *widget) {
	return dynamic_cast<Ui::FlatLabel*>(widget)
		|| dynamic_cast<Ui::LinkButton*>(widget)
		|| dynamic_cast<Ui::FlatButton*>(widget)
		|| dynamic_cast<Ui::RoundButton*>(widget)
		|| dynamic_cast<Ui::IconButton*>(widget)
		|| dynamic_cast<Ui::SettingsButton*>(widget);
}

[[nodiscard]] QJsonObject Fail(const QString &text) {
	return { { u"error"_q, text } };
}

template <typename Filter>
void ForgetTexts(Filter filter) {
	const auto parts = PartRules.size();
	const auto texts = TextRules.size() + LangRules.size();
	PartRules.erase(ranges::remove_if(PartRules, filter), end(PartRules));
	TextRules.erase(ranges::remove_if(TextRules, filter), end(TextRules));
	LangRules.erase(ranges::remove_if(LangRules, filter), end(LangRules));
	if (texts != TextRules.size() + LangRules.size()) {
		ApplyTexts();
	} else if (parts != PartRules.size()) {
		Exd::Plugins::RefreshInterface();
	}
}

[[nodiscard]] QJsonObject Run(const QJsonObject &data) {
	const auto op = data.value(u"op"_q).toString();
	if (op.startsWith(u"style_"_q)) {
		return Exd::Styles::Run(data);
	} else if (op.startsWith(u"function_"_q)) {
		return Exd::Functions::Run(data);
	}
	const auto owner = data.value(u"owner"_q).toString();
	const auto token = data.value(u"token"_q).toInteger();
	const auto id = data.value(u"id"_q).toInteger();
	const auto widget = id ? ByIdFind(id) : nullptr;
	if (id && !widget) {
		return Fail(u"gone"_q);
	} else if (widget && Protected(widget)) {
		return Fail(u"protected"_q);
	}
	if (op == u"find"_q) {
		auto list = QJsonArray();
		const auto query = ParseQuery(data);
		for (const auto found : FindAll(query, widget)) {
			list.push_back(Describe(found));
		}
		return { { u"list"_q, list } };
	} else if (op == u"tree"_q) {
		auto left = kMaxNodes;
		const auto depth = data.value(u"depth"_q).toInt(3);
		auto list = QJsonArray();
		if (widget) {
			list.push_back(Tree(widget, depth, left));
		} else {
			for (const auto window : QApplication::topLevelWidgets()) {
				list.push_back(Tree(window, depth, left));
			}
		}
		return { { u"list"_q, list } };
	} else if (op == u"describe"_q && widget) {
		return Describe(widget);
	} else if (op == u"text"_q && widget) {
		return { { u"text"_q, TextOf(widget) } };
	} else if (op == u"change"_q && widget) {
		const auto props = data.value(u"props"_q).toObject();
		if (props.contains(u"text"_q) && !props.value(u"text"_q).isNull()) {
			const auto was = TextOf(widget);
			if (!SetText(widget, was)) {
				return Fail(u"text"_q);
			}
		}
		if (props.contains(u"color"_q)
			&& !props.value(u"color"_q).isNull()
			&& (!CanColor(widget)
				|| !QColor(props.value(u"color"_q).toString()).isValid())) {
			return Fail(u"color"_q);
		}
		if (props.value(u"icon"_q).isObject()) {
			if (!Exd::Styles::MakeIcon(props.value(u"icon"_q).toObject())) {
				return Fail(u"icon"_q);
			}
		}
		GuardFor(widget)->change(owner, props);
		return {};
	} else if (op == u"watch"_q && widget) {
		auto watch = Watch{ .owner = owner, .token = token };
		for (const auto &value : data.value(u"events"_q).toArray()) {
			watch.events.push_back(value.toString());
		}
		GuardFor(widget)->watch(std::move(watch));
		return {};
	} else if (op == u"paint"_q && widget) {
		GuardFor(widget)->paint({
			.owner = owner,
			.token = token,
			.mode = data.value(u"mode"_q).toString(),
			.dynamic = data.value(u"dynamic"_q).toBool(),
			.ops = data.value(u"ops"_q).toArray(),
		});
		return {};
	} else if (op == u"ops"_q) {
		const auto ops = data.value(u"ops"_q).toArray();
		for (const auto &[target, guard] : base::duplicate(Guards)) {
			guard->setOps(token, ops);
		}
		for (auto &row : RowPaints) {
			if (row.token == token) {
				row.ops = ops;
				row.cache.clear();
				UpdateAll();
			}
		}
		return {};
	} else if (op == u"update"_q) {
		for (auto &row : RowPaints) {
			if (!token || row.token == token) {
				row.cache.clear();
			}
		}
		for (auto &rule : PartRules) {
			if (token && rule.token == token) {
				rule.cache.clear();
				Exd::Plugins::RefreshInterface();
			}
		}
		if (widget) {
			widget->update();
		} else {
			UpdateAll();
		}
		return {};
	} else if (op == u"rule"_q) {
		Rules.push_back({
			.owner = owner,
			.token = token,
			.query = ParseQuery(data),
			.props = data.value(u"props"_q).toObject(),
			.notify = data.value(u"notify"_q).toBool(),
		});
		RefreshSpy();
		const auto rule = Rules.back();
		for (const auto found : FindAll(rule.query)) {
			found->setProperty("exdRulesSeen", true);
			ApplyRule(rule, found);
		}
		return {};
	} else if (op == u"row"_q) {
		RowPaints.push_back({
			.owner = owner,
			.token = token,
			.kind = data.value(u"kind"_q).toString().toLatin1(),
			.match = data.value(u"match"_q).toObject(),
			.mode = data.value(u"mode"_q).toString(),
			.dynamic = data.value(u"dynamic"_q).toBool(),
			.ops = data.value(u"ops"_q).toArray(),
		});
		UpdateAll();
		return {};
	} else if (op == u"part"_q) {
		PartRules.push_back({
			.owner = owner,
			.token = token,
			.part = data.value(u"part"_q).toString().toLatin1(),
			.match = data.value(u"match"_q).toObject(),
			.props = data.value(u"props"_q).toObject(),
			.dynamic = data.value(u"dynamic"_q).toBool(),
			.read = data.value(u"read"_q).toBool(true),
		});
		Exd::Plugins::RefreshInterface();
		return {};
	} else if (op == u"lang"_q) {
		const auto key = data.value(u"key"_q).toString().toLatin1();
		if (Lang::FindKey(QString::fromLatin1(key)) < 0) {
			return Fail(u"no such text key"_q);
		} else if (ProtectedKey(key)) {
			return Fail(u"protected"_q);
		}
		LangRules.push_back({
			.owner = owner,
			.token = token,
			.key = key,
			.value = data.value(u"value"_q).toString().toUtf8(),
		});
		ApplyTexts();
		return {};
	} else if (op == u"lang_get"_q) {
		const auto index = Lang::FindKey(data.value(u"key"_q).toString());
		return (index < 0)
			? Fail(u"no such text key"_q)
			: QJsonObject{ { u"text"_q, Lang::ShownValue(index) } };
	} else if (op == u"texts"_q) {
		const auto mode = data.value(u"mode"_q).toString();
		const auto find = data.value(u"find"_q).toString();
		const auto pattern = QRegularExpression(
			(mode == u"regex"_q) ? find : QString());
		if (find.isEmpty() || !pattern.isValid()) {
			return Fail(u"wrong text pattern"_q);
		}
		TextRules.push_back({
			.owner = owner,
			.token = token,
			.mode = mode,
			.find = find,
			.pattern = pattern,
			.value = data.value(u"value"_q).toString(),
		});
		ApplyTexts();
		return {};
	} else if (op == u"dock"_q) {
		const auto child = AddDock(owner, data);
		if (!child) {
			return Fail(u"view"_q);
		}
		Inserted.push_back({ .owner = owner, .inserted = child });
		return Describe(child);
	} else if (op == u"insert_row"_q && widget) {
		const auto layout = dynamic_cast<Ui::VerticalLayout*>(widget);
		if (!layout) {
			return Fail(u"rows can be added only to Ui::VerticalLayout"_q);
		}
		const auto child = InsertRow(layout, data);
		if (!child) {
			return Fail(u"view"_q);
		}
		Inserted.push_back({ .owner = owner, .inserted = child });
		return Describe(child);
	} else if (op == u"insert"_q && widget) {
		const auto child = Exd::Views::Build(
			data.value(u"view"_q).toObject(),
			widget);
		if (!child) {
			return Fail(u"view"_q);
		}
		const auto x = data.value(u"x"_q).toInt();
		const auto y = data.value(u"y"_q).toInt();
		const auto width = data.value(u"width"_q).toInt();
		const auto height = data.value(u"height"_q).toInt();
		child->setGeometry(
			x,
			y,
			width > 0 ? width : child->sizeHint().width(),
			height > 0 ? height : child->sizeHint().height());
		child->show();
		child->raise();
		Inserted.push_back({ .owner = owner, .inserted = child });
		return Describe(child);
	} else if (op == u"remove"_q && widget) {
		const auto i = ranges::find(Inserted, widget, [](const Changes &value) {
			return value.inserted.data();
		});
		if (i == end(Inserted) || i->owner != owner) {
			return Fail(u"owner"_q);
		}
		Inserted.erase(i);
		widget->hide();
		widget->deleteLater();
		return {};
	} else if (op == u"click"_q && widget) {
		const auto button = dynamic_cast<Ui::AbstractButton*>(widget);
		if (!button) {
			return Fail(u"button"_q);
		}
		InvokeQueued(button, [=] {
			button->clicked(Qt::NoModifier, Qt::LeftButton);
		});
		return {};
	} else if (op == u"focus"_q && widget) {
		widget->setFocus();
		return {};
	} else if (op == u"pixel"_q && widget) {
		const auto x = data.value(u"x"_q).toInt();
		const auto y = data.value(u"y"_q).toInt();
		if (!widget->rect().contains(x, y)) {
			return Fail(u"the point is outside the element"_q);
		}
		return { { u"color"_q, widget->grab(QRect(x, y, 1, 1)).toImage(
			).pixelColor(0, 0).name(QColor::HexRgb) } };
	} else if (op == u"grab"_q && widget) {
		const auto path = data.value(u"path"_q).toString();
		return widget->grab().save(path) ? QJsonObject() : Fail(u"save"_q);
	} else if (op == u"cancel"_q) {
		for (const auto &[target, guard] : base::duplicate(Guards)) {
			guard->forgetToken(token);
		}
		Rules.erase(ranges::remove(Rules, token, &Rule::token), end(Rules));
		RowPaints.erase(
			ranges::remove(RowPaints, token, &RowPaint::token),
			end(RowPaints));
		ForgetTexts([&](const auto &rule) { return rule.token == token; });
		RefreshSpy();
		UpdateAll();
		return {};
	} else if (op == u"forget"_q) {
		ForgetOwner(owner);
		return {};
	}
	return Fail(u"unknown"_q);
}

} // namespace

QByteArray Command(const QByteArray &payload) {
	return QJsonDocument(
		Run(QJsonDocument::fromJson(payload).object())
	).toJson(QJsonDocument::Compact);
}

int64 WidgetId(not_null<QWidget*> widget) {
	return IdOf(widget);
}

bool IsProtected(not_null<QWidget*> widget) {
	return Protected(widget);
}

QWidget *WidgetById(int64 id) {
	const auto widget = ByIdFind(id);
	return (widget && !Protected(widget)) ? widget : nullptr;
}

void Protect(not_null<QWidget*> widget) {
	widget->setProperty("exdProtected", true);
}

void ForgetOwner(const QString &owner) {
	const auto hooked = Exd::Functions::ForgetOwner(owner);
	const auto styled = Exd::Styles::ForgetOwner(owner);
	if (hooked && !styled) {
		Exd::Styles::Relayout();
	}
	const auto rows = RowPaints.size();
	Rules.erase(ranges::remove(Rules, owner, &Rule::owner), end(Rules));
	RowPaints.erase(
		ranges::remove(RowPaints, owner, &RowPaint::owner),
		end(RowPaints));
	RefreshSpy();
	ForgetTexts([&](const auto &rule) { return rule.owner == owner; });
	for (const auto &[widget, guard] : base::duplicate(Guards)) {
		guard->forget(owner);
		if (guard->empty()) {
			widget->removeEventFilter(guard);
			guard->deleteLater();
			Guards.remove(widget);
		}
	}
	for (auto i = begin(Inserted); i != end(Inserted);) {
		if (i->owner == owner) {
			if (const auto widget = i->inserted.data()) {
				widget->hide();
				widget->deleteLater();
			}
			i = Inserted.erase(i);
		} else {
			++i;
		}
	}
	if (rows != RowPaints.size()) {
		UpdateAll();
	}
}

bool PartsActive(const char *name) {
	return !PartRules.empty()
		&& ranges::contains(PartRules, QByteArray(name), &PartRule::part);
}

PartLook Part(
		const char *name,
		const QString &text,
		const QJsonObject &key) {
	auto result = PartLook{ .text = text };
	if (!PartsActive(name)) {
		return result;
	}
	const auto kind = QByteArray(name);
	auto tokens = std::vector<int64>();
	for (const auto &rule : PartRules) {
		if (rule.part == kind) {
			tokens.push_back(rule.token);
		}
	}
	const auto apply = [&](const QJsonObject &props) {
		if (const auto value = props.value(u"text"_q); value.isString()) {
			result.changed = result.changed || (result.text != value.toString());
			result.text = value.toString();
		}
		if (const auto value = props.value(u"color"_q); value.isString()) {
			result.color = QColor(value.toString());
		}
		if (const auto value = props.value(u"background"_q); value.isString()) {
			result.background = QColor(value.toString());
		}
		if (const auto value = props.value(u"visible"_q); value.isBool()) {
			result.hidden = !value.toBool();
		}
	};
	const auto find = [&](int64 token) {
		return ranges::find(PartRules, token, &PartRule::token);
	};
	for (const auto token : tokens) {
		auto i = find(token);
		if (i == end(PartRules)) {
			continue;
		}
		auto matches = true;
		for (auto j = i->match.constBegin(); j != i->match.constEnd(); ++j) {
			const auto value = (j.key() == u"text"_q)
				? QJsonValue(text)
				: key.value(j.key());
			if (value != j.value()) {
				matches = false;
				break;
			}
		}
		if (!matches) {
			continue;
		} else if (!i->dynamic) {
			apply(i->props);
			continue;
		}
		auto data = key;
		data.insert(u"part"_q, QString::fromLatin1(kind));
		if (i->read || kind.startsWith("list.") || kind.startsWith("gift.") || kind == "message.tag") {
			data.insert(u"text"_q, result.text);
		}
		const auto cached = QJsonDocument(data).toJson(QJsonDocument::Compact);
		const auto k = i->cache.find(cached);
		if (k != end(i->cache)) {
			apply(k->second);
			continue;
		}
		data.insert(u"type"_q, u"widget_part"_q);
		data.insert(u"token"_q, double(token));
		const auto answer = Exd::Plugins::Call(u"event"_q, data).toObject();
		i = find(token);
		if (i == end(PartRules)) {
			continue;
		}
		if (i->cache.size() > 4096) {
			i->cache.clear();
		}
		i->cache.emplace(cached, answer);
		apply(answer);
	}
	return result;
}

QRect LayoutDocks(not_null<QWidget*> body, QRect rect) {
	for (auto i = begin(Docks); i != end(Docks);) {
		const auto widget = i->widget.data();
		if (!widget) {
			i = Docks.erase(i);
			continue;
		}
		if (widget->parentWidget() == body && !widget->isHidden()) {
			const auto across = (i->side == u"left"_q || i->side == u"right"_q);
			const auto size = std::min(
				i->size,
				(across ? rect.width() - 380 : rect.height() - 200));
			if (size > 0) {
				if (i->side == u"left"_q) {
					widget->setGeometry(rect.x(), rect.y(), size, rect.height());
					rect.setLeft(rect.left() + size);
				} else if (i->side == u"right"_q) {
					widget->setGeometry(
						rect.x() + rect.width() - size,
						rect.y(),
						size,
						rect.height());
					rect.setWidth(rect.width() - size);
				} else if (i->side == u"top"_q) {
					widget->setGeometry(rect.x(), rect.y(), rect.width(), size);
					rect.setTop(rect.top() + size);
				} else {
					widget->setGeometry(
						rect.x(),
						rect.y() + rect.height() - size,
						rect.width(),
						size);
					rect.setHeight(rect.height() - size);
				}
			}
		}
		++i;
	}
	return rect;
}

bool RowsActive(const char *kind) {
	return !RowPaints.empty()
		&& ranges::contains(RowPaints, QByteArray(kind), &RowPaint::kind);
}

bool PaintRowBefore(
		const char *kind,
		const QJsonObject &key,
		QPainter &p,
		QRect rect) {
	return PaintRows(kind, key, p, rect, true);
}

void PaintRowAfter(
		const char *kind,
		const QJsonObject &key,
		QPainter &p,
		QRect rect) {
	[[maybe_unused]] const auto ignored = PaintRows(kind, key, p, rect, false);
}

void PaintMessage(
		QPainter &p,
		not_null<HistoryView::Element*> view,
		Fn<void()> draw) {
	if (!RowsActive("message")) {
		draw();
		return;
	}
	const auto item = view->data();
	const auto rect = QRect(0, 0, view->width(), view->height());
	const auto inner = view->innerGeometry();
	const auto bubble = QRect(
		inner.x(),
		view->marginTop(),
		inner.width(),
		view->height() - view->marginTop() - view->marginBottom());
	const auto key = QJsonObject{
		{ u"dialog_id"_q, double(Exd::Plugins::DialogId(item->history()->peer)) },
		{ u"message_id"_q, double(item->id.bare) },
		{ u"out"_q, item->out() },
		{ u"service"_q, item->isService() },
		{ u"left"_q, bubble.x() },
		{ u"top"_q, bubble.y() },
		{ u"bubble_width"_q, bubble.width() },
		{ u"bubble_height"_q, bubble.height() },
	};
	if (!PaintRowBefore("message", key, p, rect)) {
		draw();
	}
	PaintRowAfter("message", key, p, rect);
}

void PaintPeerRow(
		const char *kind,
		int64 dialogId,
		QPainter &p,
		QRect rect,
		Fn<void()> draw) {
	if (!RowsActive(kind)) {
		draw();
		return;
	}
	PaintKeyRow(
		kind,
		{ { u"dialog_id"_q, double(dialogId) } },
		p,
		rect,
		std::move(draw));
}

RowScope::RowScope(
	const char *kind,
	QPainter &p,
	QRect rect,
	Fn<QJsonObject()> key)
: _kind(kind)
, _p(p)
, _rect(rect) {
	if (!RowsActive(kind)) {
		return;
	}
	_key = std::make_unique<QJsonObject>(key());
	_p.save();
	_p.translate(_rect.topLeft());
	_replaced = PaintRowBefore(_kind, *_key, _p, QRect(QPoint(), _rect.size()));
	_p.restore();
}

RowScope::~RowScope() {
	if (_key) {
		_p.save();
		_p.translate(_rect.topLeft());
		PaintRowAfter(_kind, *_key, _p, QRect(QPoint(), _rect.size()));
		_p.restore();
	}
}

bool RowScope::replaced() const {
	return _replaced;
}

void PaintKeyRow(
		const char *kind,
		const QJsonObject &key,
		QPainter &p,
		QRect rect,
		Fn<void()> draw) {
	if (!RowsActive(kind)) {
		draw();
		return;
	}
	if (!PaintRowBefore(kind, key, p, rect)) {
		draw();
	}
	PaintRowAfter(kind, key, p, rect);
}

} // namespace Exd::Widgets
