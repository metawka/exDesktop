#pragma once

#include "settings/settings_type.h"

class PeerData;

namespace Window {
class SessionController;
} // namespace Window

namespace Ui {
class VerticalLayout;
} // namespace Ui

namespace Settings {

[[nodiscard]] Type ExdId();
[[nodiscard]] Type ExdGeneralId();
[[nodiscard]] Type ExdAppearanceId();
[[nodiscard]] Type ExdChatsId();
[[nodiscard]] Type ExdPluginsId();
[[nodiscard]] Type ExdOtherId();
[[nodiscard]] Type ExdPluginsEngineId();
[[nodiscard]] Type ExdNavigationId();
[[nodiscard]] Type ExdAiChatId();
[[nodiscard]] Type ExdPrivacyId();
[[nodiscard]] Type ExdNetworkId();
[[nodiscard]] Type ExdUpdatesId();
[[nodiscard]] Type ExdSupportId();

void FillExdPluginsEngine(
	not_null<Ui::VerticalLayout*> container,
	not_null<Window::SessionController*> controller);
void ShowExdSupportBox(not_null<Window::SessionController*> controller);
void ShowExdBadgeBox(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer,
	const QString &text,
	bool supporter,
	bool second = false);
void ShowExdAppIconBox(not_null<Window::SessionController*> controller);

} // namespace Settings
