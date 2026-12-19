#pragma once

#include "ui/widgets/buttons.h"
#include <QtGui/QPainterPath>

namespace Exd::Md3 {

inline int RowGap() {
	return std::max(1, style::ConvertScale(1));
}

inline QPainterPath RowShape(QRectF r, bool first, bool last, bool horizontal = false) {
	const auto limit = std::min(r.width(), r.height()) / 2.;
	const auto big = std::min<double>(style::ConvertScale(18), limit);
	const auto small = std::min<double>(style::ConvertScale(4), limit);
	const auto a = first ? big : small;
	const auto b = last ? big : small;
	const auto tr = horizontal ? b : a;
	const auto bl = horizontal ? a : b;
	auto path = QPainterPath();
	path.moveTo(r.left() + a, r.top());
	path.lineTo(r.right() - tr, r.top());
	path.arcTo(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr, 90, -90);
	path.lineTo(r.right(), r.bottom() - b);
	path.arcTo(r.right() - 2 * b, r.bottom() - 2 * b, 2 * b, 2 * b, 0, -90);
	path.lineTo(r.left() + bl, r.bottom());
	path.arcTo(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl, 270, -90);
	path.lineTo(r.left(), r.top() + a);
	path.arcTo(r.left(), r.top(), 2 * a, 2 * a, 180, -90);
	path.closeSubpath();
	return path;
}

} // namespace Exd::Md3
