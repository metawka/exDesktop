#pragma once

namespace Ui {
class VerticalLayout;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::IconPacks {

void FillSection(
	not_null<Ui::VerticalLayout*> container,
	not_null<Window::SessionController*> controller);
void ShowInstallBox(
	not_null<Window::SessionController*> controller,
	const QString &path);
void ShowEditor(
	not_null<Window::SessionController*> controller,
	const QString &id);

} // namespace Exd::IconPacks
