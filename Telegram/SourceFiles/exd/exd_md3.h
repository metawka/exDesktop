#pragma once

namespace Window {
class SessionController;
} // namespace Window

namespace Ui {
class VerticalLayout;
} // namespace Ui

namespace Exd::Md3 {

void ApplyBeforeStyles();

[[nodiscard]] bool Enabled();
[[nodiscard]] bool RoundedSelection();
[[nodiscard]] bool FloatingField();
[[nodiscard]] bool PanelsGlass();
[[nodiscard]] bool DrawerCorners();
[[nodiscard]] bool Expressive();

void ShowHomeSettingsBox(not_null<Window::SessionController*> controller);
void ShowSettingsBox(not_null<Window::SessionController*> controller);

void SetupBoxLinks(
	not_null<QWidget*> content,
	not_null<Window::SessionController*> controller,
	const char *property,
	Fn<QString(QString key)> link);
[[nodiscard]] bool ShowIntroIfNeeded(
	not_null<Window::SessionController*> controller);

} // namespace Exd::Md3
