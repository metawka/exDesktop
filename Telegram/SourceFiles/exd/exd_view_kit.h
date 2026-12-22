#pragma once

#include "exd/exd_grouped_row.h"
#include "exd/exd_plugins_ui.h"
#include "ui/effects/animations.h"
#include "ui/effects/ripple_animation.h"
#include "ui/widgets/checkbox.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLayout>
#include <QtWidgets/QPushButton>

namespace Exd::Kit {

[[nodiscard]] inline int Px(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] inline QColor RowFill(double over = 0.) {
	return anim::color(st::windowBg->c, st::windowFg->c, .055 + .035 * over);
}

[[nodiscard]] inline QColor Tonal(double over = 0.) {
	return anim::color(
		st::windowBg->c,
		st::windowBgActive->c,
		.18 + .06 * over);
}

[[nodiscard]] inline bool PlainBackground(not_null<const QWidget*> widget) {
	return widget->property("exdBg").toJsonObject().isEmpty();
}

[[nodiscard]] inline std::optional<QColor> OwnColor(
		not_null<const QWidget*> widget) {
	const auto value = widget->property("exdColor");
	return value.isValid()
		? std::make_optional(QColor::fromRgba(
			QRgb(uint32(value.toLongLong()))))
		: std::nullopt;
}

// Feedback
class Feedback final {
public:
	explicit Feedback(not_null<QWidget*> widget) : _widget(widget) {
	}

	void hover(bool over) {
		if (_over != over) {
			_over = over;
			_hover.start(
				[=] { _widget->update(); },
				over ? 0. : 1.,
				over ? 1. : 0.,
				st::universalDuration);
		}
	}
	[[nodiscard]] double value() {
		return _hover.value(_over ? 1. : 0.);
	}
	void press(QPoint point, const QPainterPath &shape) {
		if (anim::Disabled()) {
			return;
		}
		const auto size = _widget->size();
		_ripple = std::make_unique<Ui::RippleAnimation>(
			st::defaultRippleAnimation,
			Ui::RippleAnimation::MaskByDrawer(size, false, [&](QPainter &p) {
				p.drawPath(shape);
			}),
			[=] { _widget->update(); });
		_ripple->add(point);
	}
	void release() {
		if (_ripple) {
			_ripple->lastStop();
		}
	}
	void paint(QPainter &p, QColor color) {
		if (_ripple) {
			color.setAlphaF(.14);
			_ripple->paint(p, 0, 0, _widget->width(), &color);
			if (_ripple->empty()) {
				_ripple = nullptr;
			}
		}
	}

private:
	const not_null<QWidget*> _widget;
	Ui::Animations::Simple _hover;
	std::unique_ptr<Ui::RippleAnimation> _ripple;
	bool _over = false;

};

// Button
class Button final : public QPushButton {
public:
	Button(QWidget *parent, const QJsonObject &node)
	: QPushButton(node.value(u"text"_q).toString(), parent)
	, _feedback(this)
	, _look(node.value(u"look"_q).toString())
	, _icon(Exd::Plugins::PluginMenuIcon(node.value(u"icon"_q).toString())) {
		setCursor(Qt::PointingHandCursor);
		setFocusPolicy(Qt::TabFocus);
		if (!node.value(u"size"_q).isDouble()) {
			setFont(st::semiboldFont->f);
		}
	}

	QSize sizeHint() const override {
		if (!PlainBackground(this)) {
			return QPushButton::sizeHint();
		}
		const auto metrics = QFontMetrics(font());
		return QSize(
			metrics.horizontalAdvance(text()) + Px(44) + iconSkip(),
			std::max(Px(36), metrics.height() + Px(14)));
	}
	QSize minimumSizeHint() const override {
		return PlainBackground(this)
			? QSize(Px(48), sizeHint().height())
			: QPushButton::minimumSizeHint();
	}

protected:
	void enterEvent(QEnterEvent *e) override {
		_feedback.hover(true);
		QPushButton::enterEvent(e);
	}
	void leaveEvent(QEvent *e) override {
		_feedback.hover(false);
		QPushButton::leaveEvent(e);
	}
	void mousePressEvent(QMouseEvent *e) override {
		if (e->button() == Qt::LeftButton && PlainBackground(this)) {
			_feedback.press(e->pos(), shape());
		}
		QPushButton::mousePressEvent(e);
	}
	void mouseReleaseEvent(QMouseEvent *e) override {
		_feedback.release();
		QPushButton::mouseReleaseEvent(e);
	}
	void paintEvent(QPaintEvent *e) override {
		if (!PlainBackground(this)) {
			QPushButton::paintEvent(e);
			return;
		}
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		if (!isEnabled()) {
			p.setOpacity(.4);
		}
		const auto over = _feedback.value();
		const auto danger = (_look == u"danger"_q);
		const auto attention = st::attentionButtonFg->c;
		const auto bg = (_look == u"tonal"_q)
			? Tonal(over)
			: (_look == u"text"_q)
			? anim::with_alpha(st::windowActiveTextFg->c, .1 * over)
			: danger
			? anim::with_alpha(attention, .12 + .06 * over)
			: anim::color(st::activeButtonBg, st::activeButtonBgOver, over);
		const auto fg = OwnColor(this).value_or((_look == u"tonal"_q
			|| _look == u"text"_q)
			? st::windowActiveTextFg->c
			: danger
			? attention
			: st::activeButtonFg->c);
		p.fillPath(shape(), bg);
		_feedback.paint(p, fg);
		const auto metrics = QFontMetrics(font());
		const auto available = std::max(width() - Px(24) - iconSkip(), 0);
		const auto label = metrics.elidedText(
			text(),
			Qt::ElideRight,
			available);
		const auto textWidth = metrics.horizontalAdvance(label);
		auto left = (width() - textWidth - iconSkip()) / 2;
		if (_icon) {
			_icon->paint(
				p,
				left - Px(2),
				(height() - _icon->height()) / 2,
				width(),
				fg);
			left += iconSkip();
		}
		p.setFont(font());
		p.setPen(fg);
		p.drawText(
			QRect(left, 0, textWidth + Px(2), height()),
			Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
			label);
	}

private:
	[[nodiscard]] int iconSkip() const {
		return _icon ? (_icon->width() + Px(4)) : 0;
	}
	[[nodiscard]] QPainterPath shape() const {
		auto path = QPainterPath();
		const auto radius = std::min(height() / 2., double(Px(20)));
		path.addRoundedRect(QRectF(rect()), radius, radius);
		return path;
	}

	Feedback _feedback;
	QString _look;
	const style::icon *_icon = nullptr;

};

// Check
class Check final : public QCheckBox {
public:
	Check(QWidget *parent, const QString &text, bool checked, bool toggle)
	: QCheckBox(text, parent)
	, _toggle(toggle) {
		if (toggle) {
			_view = std::make_unique<Ui::ToggleView>(
				st::infoProfileToggle,
				checked,
				[=] { update(); });
		} else {
			_view = std::make_unique<Ui::CheckView>(
				st::defaultCheck,
				checked,
				[=] { update(); });
		}
		setChecked(checked);
		setCursor(Qt::PointingHandCursor);
		setFont(st::boxTextFont->f);
		connect(this, &QCheckBox::toggled, this, [=](bool now) {
			_view->setChecked(now, anim::type::normal);
		});
	}

	void sync() {
		_view->setChecked(isChecked(), anim::type::normal);
	}

	QSize sizeHint() const override {
		const auto view = _view->getSize();
		const auto metrics = QFontMetrics(font());
		const auto label = text().isEmpty()
			? 0
			: (metrics.horizontalAdvance(text()) + Px(12));
		return QSize(
			view.width() + label,
			std::max(view.height(), metrics.height()) + Px(12));
	}
	QSize minimumSizeHint() const override {
		return QSize(_view->getSize().width(), sizeHint().height());
	}

protected:
	bool hitButton(const QPoint &point) const override {
		return rect().contains(point);
	}
	void paintEvent(QPaintEvent*) override {
		auto p = QPainter(this);
		if (!isEnabled()) {
			p.setOpacity(.4);
		}
		const auto view = _view->getSize();
		const auto top = (height() - view.height()) / 2;
		_view->paint(p, _toggle ? (width() - view.width()) : 0, top, width());
		if (text().isEmpty()) {
			return;
		}
		p.setFont(font());
		p.setPen(OwnColor(this).value_or(st::windowFg->c));
		const auto skip = view.width() + Px(12);
		const auto area = _toggle
			? QRect(0, 0, width() - skip, height())
			: QRect(skip, 0, width() - skip, height());
		p.drawText(
			area,
			Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
			QFontMetrics(font()).elidedText(
				text(),
				Qt::ElideRight,
				area.width()));
	}

private:
	std::unique_ptr<Ui::AbstractCheckView> _view;
	bool _toggle = false;

};

// Group
[[nodiscard]] inline bool Neighbour(not_null<QWidget*> widget, int step) {
	const auto fixed = widget->property("exdGroup");
	if (fixed.isValid()) {
		return (fixed.toInt() & ((step < 0) ? 1 : 2)) != 0;
	}
	const auto parent = widget->parentWidget();
	const auto layout = parent ? parent->layout() : nullptr;
	if (!layout) {
		return false;
	}
	for (auto i = layout->indexOf(widget) + step
		; i >= 0 && i < layout->count()
		; i += step) {
		const auto other = layout->itemAt(i)->widget();
		if (other && other->isVisibleTo(parent)) {
			return other->property("exdKitRow").toBool();
		}
	}
	return false;
}

[[nodiscard]] inline QPainterPath GroupShape(not_null<QWidget*> widget) {
	const auto above = Neighbour(widget, -1);
	const auto below = Neighbour(widget, 1);
	const auto inset = Px(10);
	const auto gap = above ? Md3::RowGap() : 0;
	return Md3::RowShape(
		QRectF(
			inset,
			gap,
			std::max(widget->width() - 2 * inset, 1),
			std::max(widget->height() - gap, 1)),
		!above,
		!below);
}

class Card final : public QWidget {
public:
	explicit Card(QWidget *parent) : QWidget(parent) {
		setProperty("exdKitRow", true);
	}

protected:
	void paintEvent(QPaintEvent*) override {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		p.fillPath(GroupShape(this), RowFill());
	}

};

// Row
class Row final : public QAbstractButton {
public:
	Row(QWidget *parent, const QJsonObject &node)
	: QAbstractButton(parent)
	, _feedback(this) {
		setProperty("exdKitRow", true);
		auto policy = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		policy.setHeightForWidth(true);
		setSizePolicy(policy);
		apply(node);
	}

	void apply(const QJsonObject &data) {
		const auto read = [&](const QString &key, QString &to) {
			if (data.contains(key)) {
				to = data.value(key).toString();
			}
		};
		read(u"title"_q, _title);
		read(u"subtitle"_q, _subtitle);
		read(u"value"_q, _value);
		if (data.contains(u"icon"_q)) {
			_icon = Exd::Plugins::PluginMenuIcon(data.value(u"icon"_q).toString());
		}
		if (data.contains(u"danger"_q)) {
			_danger = data.value(u"danger"_q).toBool();
		}
		if (data.contains(u"link"_q)) {
			_link = data.value(u"link"_q).toBool();
		}
		if (data.value(u"checked"_q).isBool()) {
			setToggled(data.value(u"checked"_q).toBool());
		}
		setAccessibleName(_title);
		setCursor(interactive()
			? Qt::PointingHandCursor
			: Qt::ArrowCursor);
		updateGeometry();
		update();
	}
	void setToggled(bool value) {
		if (_toggle) {
			_toggle->setChecked(value, anim::type::normal);
		} else {
			_toggle = std::make_unique<Ui::ToggleView>(
				st::infoProfileToggle,
				value,
				[=] { update(); });
		}
	}
	[[nodiscard]] bool toggles() const {
		return _toggle != nullptr;
	}
	[[nodiscard]] bool toggled() const {
		return _toggle && _toggle->checked();
	}
	[[nodiscard]] bool interactive() const {
		return _link || _toggle || _expand;
	}
	void setExpand(Fn<void()> expand) {
		_expand = std::move(expand);
		setCursor(Qt::PointingHandCursor);
		update();
	}
	void setExpanded(bool expanded) {
		_expanded = expanded;
		update();
	}

	bool hasHeightForWidth() const override {
		return true;
	}
	int heightForWidth(int width) const override {
		const auto inner = textWidth(width);
		auto result = textHeight(_title, st::boxTextFont->f, inner);
		if (!_subtitle.isEmpty()) {
			result += Px(2)
				+ textHeight(_subtitle, st::normalFont->f, inner);
		}
		if (stacked(width)) {
			result += Px(2)
				+ textHeight(_value, st::boxTextFont->f, inner);
		}
		return std::max(
			result + Px(20) + (Neighbour(
				const_cast<Row*>(this), -1) ? Md3::RowGap() : 0),
			Px(44));
	}
	QSize sizeHint() const override {
		const auto now = std::max(width(), Px(280));
		return QSize(Px(280), heightForWidth(now));
	}
	QSize minimumSizeHint() const override {
		return QSize(Px(120), Px(44));
	}

protected:
	void enterEvent(QEnterEvent *e) override {
		_feedback.hover(interactive());
	}
	void leaveEvent(QEvent *e) override {
		_feedback.hover(false);
	}
	[[nodiscard]] bool inExpand(QPoint point) const {
		const auto right = _toggle
			? (_toggle->getSize().width() + Px(36))
			: 0;
		return _expand && (point.x() < width() - right);
	}
	void mousePressEvent(QMouseEvent *e) override {
		if (!interactive()) {
			e->ignore();
			return;
		}
		_expandPressed = (e->button() == Qt::LeftButton)
			&& inExpand(e->pos());
		if (_expandPressed) {
			_feedback.press(e->pos(), GroupShape(this));
			return;
		}
		if (e->button() == Qt::LeftButton) {
			_feedback.press(e->pos(), GroupShape(this));
		}
		QAbstractButton::mousePressEvent(e);
	}
	void mouseReleaseEvent(QMouseEvent *e) override {
		_feedback.release();
		if (std::exchange(_expandPressed, false)) {
			if (inExpand(e->pos())) {
				const auto expand = _expand;
				expand();
			}
			return;
		}
		QAbstractButton::mouseReleaseEvent(e);
	}
	void showEvent(QShowEvent *e) override {
		refreshAround();
	}
	void hideEvent(QHideEvent *e) override {
		refreshAround();
	}
	void paintEvent(QPaintEvent*) override {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		const auto path = GroupShape(this);
		p.fillPath(path, RowFill(_feedback.value()));
		_feedback.paint(p, st::windowFg->c);
		if (!isEnabled()) {
			p.setOpacity(.45);
		}
		const auto area = path.boundingRect().toRect();
		const auto fg = _danger
			? st::attentionButtonFg->c
			: OwnColor(this).value_or(st::windowFg->c);
		if (_icon) {
			const auto x = area.x() + Px(10);
			const auto y = area.y() + (area.height() - _icon->height()) / 2;
			if (_danger) {
				_icon->paint(p, x, y, width(), fg);
			} else {
				_icon->paint(p, x, y, width());
			}
		}
		const auto inner = textWidth(width());
		const auto title = textHeight(_title, st::boxTextFont->f, inner);
		const auto subtitle = _subtitle.isEmpty()
			? 0
			: textHeight(_subtitle, st::normalFont->f, inner);
		const auto below = stacked(width());
		const auto value = below
			? textHeight(_value, st::boxTextFont->f, inner)
			: 0;
		const auto full = title
			+ (subtitle ? (Px(2) + subtitle) : 0)
			+ (below ? (Px(2) + value) : 0);
		const auto left = textLeft();
		auto top = area.y() + (area.height() - full) / 2;
		p.setFont(st::boxTextFont->f);
		p.setPen(fg);
		p.drawText(QRect(left, top, inner, title), Flags(), _title);
		if (subtitle) {
			top += title + Px(2);
			p.setFont(st::normalFont->f);
			p.setPen(st::windowSubTextFg->c);
			p.drawText(QRect(left, top, inner, subtitle), Flags(), _subtitle);
		}
		if (below) {
			top += (subtitle ? subtitle : title) + Px(2);
			p.setFont(st::boxTextFont->f);
			p.setPen(st::windowActiveTextFg->c);
			p.drawText(QRect(left, top, inner, value), Flags(), _value);
		}
		if (_expand) {
			const auto skip = _toggle
				? (_toggle->getSize().width() + Px(12))
				: (_value.isEmpty() || below)
				? 0
				: (valueWidth() + Px(12));
			const auto x = area.x() + area.width() - Px(15) - skip;
			const auto y = area.y() + area.height() / 2.;
			const auto up = _expanded ? -1. : 1.;
			p.setPen(QPen(
				st::windowSubTextFg->c,
				style::ConvertScaleExact(1.6),
				Qt::SolidLine,
				Qt::RoundCap,
				Qt::RoundJoin));
			p.setBrush(Qt::NoBrush);
			p.drawPolyline(QPolygonF{
				QPointF(x - Px(4), y - up * Px(2)),
				QPointF(x, y + up * Px(2)),
				QPointF(x + Px(4), y - up * Px(2)) });
		}
		if (_toggle) {
			const auto size = _toggle->getSize();
			_toggle->paint(
				p,
				area.x() + area.width() - Px(11) - size.width(),
				area.y() + (area.height() - size.height()) / 2,
				width());
		} else if (!_value.isEmpty() && !below) {
			const auto w = valueWidth();
			p.setFont(st::boxTextFont->f);
			p.setPen(st::windowActiveTextFg->c);
			p.drawText(
				QRect(
					area.x() + area.width() - Px(11) - w,
					area.y(),
					w,
					area.height()),
				Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
				QFontMetrics(st::boxTextFont->f).elidedText(
					_value,
					Qt::ElideRight,
					w));
		}
	}

private:
	[[nodiscard]] static int Flags() {
		return Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
	}
	[[nodiscard]] static int textHeight(
			const QString &text,
			const QFont &font,
			int width) {
		return QFontMetrics(font).boundingRect(
			QRect(0, 0, std::max(width, 1), 1 << 20),
			Flags(),
			text.isEmpty() ? u" "_q : text).height();
	}
	[[nodiscard]] int textLeft() const {
		return _icon ? Px(60) : Px(22);
	}
	[[nodiscard]] int valueWidth() const {
		return QFontMetrics(st::boxTextFont->f).horizontalAdvance(_value) + 1;
	}
	[[nodiscard]] bool stacked(int width) const {
		if (_value.isEmpty() || _toggle) {
			return false;
		}
		const auto title = QFontMetrics(
			st::boxTextFont->f).horizontalAdvance(_title);
		return title + valueWidth() + Px(16)
			> width - textLeft() - Px(24);
	}
	[[nodiscard]] int textWidth(int width) const {
		const auto right = _toggle
			? (_toggle->getSize().width() + Px(12))
			: (_value.isEmpty() || stacked(width))
			? 0
			: (valueWidth() + Px(12));
		return std::max(
			width - textLeft() - Px(21) - right - (_expand ? Px(18) : 0),
			Px(40));
	}
	void refreshAround() {
		if (const auto parent = parentWidget()) {
			parent->update();
		}
	}

	Feedback _feedback;
	QString _title;
	QString _subtitle;
	QString _value;
	const style::icon *_icon = nullptr;
	std::unique_ptr<Ui::ToggleView> _toggle;
	Fn<void()> _expand;
	bool _expanded = false;
	bool _expandPressed = false;
	bool _danger = false;
	bool _link = false;

};

// Header
class Header final : public QWidget {
public:
	Header(QWidget *parent, const QString &text)
	: QWidget(parent)
	, _text(text) {
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	}

	void setText(const QString &text) {
		_text = text;
		update();
	}
	QSize sizeHint() const override {
		const auto font = QFontMetrics(st::defaultSubsectionTitle.style.font->f);
		return QSize(
			font.horizontalAdvance(_text) + Px(48),
			font.height() + Px(20));
	}

protected:
	void paintEvent(QPaintEvent*) override {
		auto p = QPainter(this);
		const auto &font = st::defaultSubsectionTitle.style.font->f;
		const auto area = rect().marginsRemoved(
			{ Px(24), Px(12), Px(24), Px(6) });
		p.setFont(font);
		p.setPen(st::windowActiveTextFg->c);
		p.drawText(
			area,
			Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
			QFontMetrics(font).elidedText(
				_text,
				Qt::ElideRight,
				area.width()));
	}

private:
	QString _text;

};

// Chips
class Chips final : public QAbstractButton {
public:
	Chips(QWidget *parent, const QJsonObject &node)
	: QAbstractButton(parent)
	, _feedback(this) {
		auto policy = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		policy.setHeightForWidth(true);
		setSizePolicy(policy);
		setMouseTracking(true);
		apply(node);
	}

	Fn<void(int)> chosen;

	void apply(const QJsonObject &data) {
		if (data.contains(u"items"_q)) {
			_items.clear();
			for (const auto &item : data.value(u"items"_q).toArray()) {
				_items.push_back(item.toString());
			}
			updateGeometry();
		}
		_selected.clear();
		for (const auto &index : data.value(u"selected"_q).toArray()) {
			_selected.push_back(index.toInt(-1));
		}
		update();
	}

	bool hasHeightForWidth() const override {
		return true;
	}
	int heightForWidth(int width) const override {
		const auto rects = place(width);
		return rects.empty()
			? 0
			: (rects.back().y() + rects.back().height() + Px(6));
	}
	QSize sizeHint() const override {
		return QSize(Px(280), heightForWidth(std::max(width(), Px(280))));
	}
	QSize minimumSizeHint() const override {
		return QSize(Px(120), Px(44));
	}

protected:
	void mouseMoveEvent(QMouseEvent *e) override {
		setOver(find(e->pos()));
		QAbstractButton::mouseMoveEvent(e);
	}
	void leaveEvent(QEvent *e) override {
		setOver(-1);
	}
	void mousePressEvent(QMouseEvent *e) override {
		_pressed = (e->button() == Qt::LeftButton) ? find(e->pos()) : -1;
		if (_pressed < 0) {
			e->ignore();
			return;
		}
		auto shape = QPainterPath();
		const auto rect = QRectF(place(width())[_pressed]);
		shape.addRoundedRect(rect, Px(10), Px(10));
		_feedback.press(e->pos(), shape);
	}
	void mouseReleaseEvent(QMouseEvent *e) override {
		_feedback.release();
		const auto was = std::exchange(_pressed, -1);
		if (was >= 0 && was == find(e->pos()) && chosen) {
			chosen(was);
		}
	}
	void paintEvent(QPaintEvent*) override {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		if (!isEnabled()) {
			p.setOpacity(.45);
		}
		const auto rects = place(width());
		p.setFont(st::semiboldFont->f);
		for (auto i = 0; i != int(rects.size()); ++i) {
			const auto active = ranges::contains(_selected, i);
			const auto over = (i == _over) ? 1. : 0.;
			p.setPen(Qt::NoPen);
			p.setBrush(active
				? anim::color(st::activeButtonBg, st::activeButtonBgOver, over)
				: RowFill(over));
			p.drawRoundedRect(rects[i], Px(10), Px(10));
			p.setPen(active ? st::activeButtonFg->c : st::windowFg->c);
			p.drawText(
				rects[i],
				Qt::AlignCenter | Qt::TextSingleLine,
				QFontMetrics(st::semiboldFont->f).elidedText(
					_items[i],
					Qt::ElideRight,
					rects[i].width() - Px(16)));
		}
		_feedback.paint(p, st::windowFg->c);
	}

private:
	[[nodiscard]] std::vector<QRect> place(int width) const {
		auto result = std::vector<QRect>();
		const auto metrics = QFontMetrics(st::semiboldFont->f);
		const auto left = Px(10);
		const auto limit = std::max(width - left, left + Px(40));
		auto x = left;
		auto y = Px(6);
		for (const auto &item : _items) {
			const auto w = std::min(
				metrics.horizontalAdvance(item) + Px(28),
				limit - left);
			if (x > left && x + w > limit) {
				x = left;
				y += Px(38);
			}
			result.push_back(QRect(x, y, w, Px(32)));
			x += w + Px(6);
		}
		return result;
	}
	[[nodiscard]] int find(QPoint point) const {
		const auto rects = place(width());
		for (auto i = 0; i != int(rects.size()); ++i) {
			if (rects[i].contains(point)) {
				return i;
			}
		}
		return -1;
	}
	void setOver(int index) {
		if (_over != index) {
			_over = index;
			setCursor(index >= 0
				? Qt::PointingHandCursor
				: Qt::ArrowCursor);
			update();
		}
	}

	Feedback _feedback;
	std::vector<QString> _items;
	std::vector<int> _selected;
	int _over = -1;
	int _pressed = -1;

};

} // namespace Exd::Kit
