#pragma once

namespace Exd::WsProxy {

[[nodiscard]] bool Available();
[[nodiscard]] bool Enabled();
void Start();
void SetEnabled(bool enabled);
void Restart();

} // namespace Exd::WsProxy
