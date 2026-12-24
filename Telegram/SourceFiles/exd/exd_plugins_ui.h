#pragma once

#include "base/object_ptr.h"

class QMenu;
class PeerData;
class HistoryItem;

namespace Ui {
class RpWidget;
class AbstractButton;
class VerticalLayout;
class BoxContent;
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::Plugins {

void FillPluginsList(
	not_null<Ui::VerticalLayout*> container,
	not_null<Window::SessionController*> controller);

void ShowPluginSettings(
	not_null<Window::SessionController*> controller,
	const QString &id);

void PaintPuzzle(QPainter &p, QRectF rect, QColor color);
void ShowSourceBox(
	not_null<Window::SessionController*> controller,
	const QString &path);
void ShowGuardLevelBox(not_null<Window::SessionController*> controller);
void ShowBoxInPluginsWindow(
	not_null<Window::SessionController*> controller,
	object_ptr<Ui::BoxContent> box);

void ShowUnknownSourcesWarning(
	not_null<Window::SessionController*> controller,
	Fn<void(bool)> done);
void SharePluginFile(
	not_null<Window::SessionController*> controller,
	const QString &path);
[[nodiscard]] bool IsKpmFile(const QString &path);
void ShowKpmCollection(
	not_null<Window::SessionController*> controller,
	const QString &path);
void ShowInstallBox(
	not_null<Window::SessionController*> controller,
	const QString &path,
	bool trusted);

void ChooseAndInstall(not_null<Window::SessionController*> controller);
void FillPluginsPage(
	not_null<Ui::RpWidget*> root,
	not_null<Window::SessionController*> controller,
	Fn<void()> back);
void ShowPluginsWindow(
	not_null<Window::SessionController*> controller,
	bool engine = false);
void ShowPortBox(
	not_null<Window::SessionController*> controller,
	const QString &path);

struct PortBarState {
	QString name;
	QString status;
	float64 progress = 0.;
	bool active = false;
	bool finished = false;
	bool failed = false;
};

[[nodiscard]] rpl::producer<PortBarState> PortBarValue();
void HidePortTask();
void RunGuard(
	not_null<Window::SessionController*> controller,
	const QString &path,
	const QString &id);
void ShowPortedPlugins(not_null<Window::SessionController*> controller);
void OpenPortTask(not_null<Window::SessionController*> controller);
void OpenPortChat(
	not_null<Window::SessionController*> controller,
	const QString &path);
[[nodiscard]] object_ptr<Ui::RpWidget> CreatePortView(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	const QString &topic,
	Fn<void(QString)> status,
	Fn<void()> close = nullptr);
void StopPortTopic(const QString &topic);
void SetupTopicIcon(
	not_null<Ui::AbstractButton*> widget,
	not_null<Window::SessionController*> controller,
	const QString &icon,
	int size);
void ShowPortSetupBox(
	not_null<Window::SessionController*> controller,
	const QString &path);
void ShowPermissionAlert(
	not_null<Window::SessionController*> controller,
	const QJsonObject &data,
	Fn<void(QJsonValue)> answer);

void AddChatMenuItems(
	const Fn<void(QString, Fn<void()>, const style::icon*)> &add,
	not_null<PeerData*> peer);

void AddProfileMenuItems(
	const Fn<void(QString, Fn<void()>, const style::icon*)> &add,
	not_null<PeerData*> peer);
[[nodiscard]] const style::icon *PluginMenuIcon(const QString &name);
void AddSettingsMenuItems(
	const QString &type,
	const Fn<void(QString, Fn<void()>, const style::icon*)> &add);
void FillFieldMenu(not_null<QMenu*> menu, int64 dialogId);
[[nodiscard]] bool SettingsRowMenuCancelled(
	const QString &title,
	const QString &link);
void AddDrawerMenuItems(const Fn<void(QString, Fn<void()>, const style::icon*)> &add);
void AddMessageMenuItems(
	not_null<Ui::PopupMenu*> menu,
	not_null<HistoryItem*> item);

} // namespace Exd::Plugins
