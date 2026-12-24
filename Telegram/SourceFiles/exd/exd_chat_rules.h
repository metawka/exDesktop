#pragma once

class PeerData;
class History;

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::ChatRules {

enum class Kind {
	Read,
	Typing,
	Deleted,
};

enum class Rule {
	Default,
	Always,
	Never,
};

[[nodiscard]] Rule Get(uint64 peerId, Kind kind);
void Set(uint64 peerId, Kind kind, Rule rule);
[[nodiscard]] int Count();
[[nodiscard]] rpl::producer<int> CountValue();

// Checks
[[nodiscard]] bool HideRead(uint64 peerId);
[[nodiscard]] bool HideTyping(uint64 peerId);
[[nodiscard]] bool SaveDeleted(uint64 peerId);
[[nodiscard]] bool SaveDeletedAnywhere();

// Read
void SendRead(
	not_null<Window::SessionController*> controller,
	not_null<History*> history,
	MsgId rootId,
	MsgId tillId);

// Boxes
void ShowBox(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);
void ShowList(not_null<Window::SessionController*> controller);

} // namespace Exd::ChatRules
