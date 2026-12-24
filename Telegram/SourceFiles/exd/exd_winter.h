#pragma once

class QPainter;

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Exd::Winter {

enum class Mode {
	Auto,
	Always,
	Off,
};

[[nodiscard]] bool Active();
[[nodiscard]] rpl::producer<bool> ActiveValue();

void Attach(not_null<Ui::RpWidget*> body);
void PaintHat(QPainter &p, QRect logo);

} // namespace Exd::Winter
