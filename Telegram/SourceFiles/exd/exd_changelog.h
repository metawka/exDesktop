#pragma once

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::Changelog {

void Start();
void Show(not_null<Window::SessionController*> controller);

} // namespace Exd::Changelog
