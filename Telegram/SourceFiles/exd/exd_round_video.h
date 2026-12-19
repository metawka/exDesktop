#pragma once

namespace Window {
class SessionController;
} // namespace Window

namespace Api {
struct SendAction;
} // namespace Api

namespace Exd::RoundVideo {

void ShowForPath(
	not_null<Window::SessionController*> controller,
	const QString &path,
	Api::SendAction action);

} // namespace Exd::RoundVideo
