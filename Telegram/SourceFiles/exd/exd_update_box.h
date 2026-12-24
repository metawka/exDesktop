#pragma once

namespace Ui {
class RpWidget;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Exd {

void ShowUpdateBox(
	not_null<Window::SessionController*> controller,
	bool updated = false);

} // namespace Exd
