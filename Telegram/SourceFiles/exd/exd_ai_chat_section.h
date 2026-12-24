#pragma once

namespace Window {
class SessionController;
} // namespace Window

namespace Exd {

void ShowAiChatSection(
	not_null<Window::SessionController*> controller,
	const QString &topic = QString());

} // namespace Exd
