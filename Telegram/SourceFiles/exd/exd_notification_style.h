#pragma once

#include "exd/exd_md3.h"
#include "exd/exd_config.h"
#include "ui/userpic_view.h"
#include "ui/widgets/buttons.h"
#include "styles/style_window.h"

#include <QtGui/QPainterPath>

namespace Exd::ToastStyle {

[[nodiscard]] inline int PhotoSize() {
	return Md3::Enabled() ? style::ConvertScale(50) : st::notifyPhotoSize;
}

[[nodiscard]] inline QPoint PhotoPos() {
	return Md3::Enabled()
		? QPoint(style::ConvertScale(14), (st::notifyMinHeight - PhotoSize()) / 2)
		: st::notifyPhotoPos;
}

[[nodiscard]] inline QPoint ClosePos() {
	const auto inset = style::ConvertScale(6);
	return Md3::Enabled() ? QPoint(inset, inset) : st::notifyClosePos;
}

[[nodiscard]] inline int TitleTop() {
	return Md3::Enabled() ? style::ConvertScale(11) : st::notifyTextTop;
}

[[nodiscard]] inline int BodyTop() {
	return Md3::Enabled() ? style::ConvertScale(15) : st::notifyItemTop;
}

[[nodiscard]] inline int ReplyInset() {
	return Md3::Enabled() ? style::ConvertScale(10) : st::notifyBorderWidth;
}

inline void SetupWindow(QWidget *widget) {
	widget->setAttribute(Md3::Enabled()
		? Qt::WA_TranslucentBackground
		: Qt::WA_OpaquePaintEvent);
}

[[nodiscard]] inline QColor Background() {
	return style::Md3Grouped()
		? Ui::Md3PlaqueBg(st::windowBg->c)
		: st::notificationBg->c;
}

[[nodiscard]] inline int Gap() {
	return style::Md3Grouped()
		? std::max(1, style::ConvertScale(1))
		: st::notifyDeltaY;
}

enum Neighbour { Above = 1, Below = 2 };

[[nodiscard]] inline int Neighbours(int index, int count, bool fromTop) {
	const auto row = fromTop ? index : count - index - 1;
	return (row > 0 ? Above : 0) | (row + 1 < count ? Below : 0);
}

inline void SetRow(QWidget *widget, int index, int count, bool fromTop) {
	const auto neighbours = Neighbours(index, count, fromTop);
	if (widget->property("exdNeighbours").toInt() != neighbours) {
		widget->setProperty("exdNeighbours", neighbours);
		widget->update();
	}
}

inline void ClipCard(QPainter &p, QRect rect, int neighbours, double scale = 1.) {
	if (!Md3::Enabled()) {
		return;
	}
	const auto half = std::min(rect.width(), rect.height()) / 2.;
	const auto maximum = std::min(half, style::ConvertScale(18.) * scale);
	const auto outer = Bool(u"single_corner_radius"_q)
		? maximum * Ui::UserpicCorners() / 28.
		: maximum;
	const auto inner = style::Md3Grouped()
		? std::min(outer, style::ConvertScale(4.) * scale)
		: outer;
	const auto top = (neighbours & Above) ? inner : outer;
	const auto bottom = (neighbours & Below) ? inner : outer;
	const auto r = QRectF(rect);
	auto path = QPainterPath();
	path.moveTo(r.left(), r.top() + top);
	path.arcTo(r.left(), r.top(), 2 * top, 2 * top, 180, -90);
	path.lineTo(r.right() - top, r.top());
	path.arcTo(r.right() - 2 * top, r.top(), 2 * top, 2 * top, 90, -90);
	path.lineTo(r.right(), r.bottom() - bottom);
	path.arcTo(r.right() - 2 * bottom, r.bottom() - 2 * bottom,
		2 * bottom, 2 * bottom, 0, -90);
	path.lineTo(r.left() + bottom, r.bottom());
	path.arcTo(r.left(), r.bottom() - 2 * bottom, 2 * bottom, 2 * bottom, -90, -90);
	path.closeSubpath();
	p.setRenderHint(QPainter::Antialiasing);
	p.setClipPath(path, Qt::IntersectClip);
}

inline void ClipWindow(QPainter &p, QWidget *widget) {
	ClipCard(p, widget->rect(), widget->property("exdNeighbours").toInt());
}

inline void PaintFrame(QPainter &p, int w, int h) {
	if (Md3::Enabled()) {
		return;
	}
	const auto border = st::notifyBorderWidth;
	p.fillRect(0, 0, w - border, border, st::notifyBorder->b);
	p.fillRect(w - border, 0, border, h - border, st::notifyBorder->b);
	p.fillRect(border, h - border, w - border, border, st::notifyBorder->b);
	p.fillRect(0, border, border, h - border, st::notifyBorder->b);
}

} // namespace Exd::ToastStyle
