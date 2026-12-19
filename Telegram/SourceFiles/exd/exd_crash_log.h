#pragma once

#include <QtCore/QDateTime>

namespace Exd::CrashLog {

struct Report {
	QString path;
	QString dump;
	QString time;
	QString reason;
	QString plugin;
	QString method;
	bool pluginCrash = false;
};

void Install();
[[nodiscard]] QString Folder();
[[nodiscard]] std::optional<Report> TakeNewReport();
[[nodiscard]] bool ClientCrashSince(const QDateTime &since);

void Note(const char *format, ...);
void NoteRequest(unsigned id);
void SetPluginContext(const QString &method, const QString &plugin);
[[nodiscard]] QString CurrentPluginId();
void EnterPluginUi(const QString &plugin);
void LeavePluginUi();
[[nodiscard]] bool PluginCrashSince(const QDateTime &since);
[[nodiscard]] int PluginCrashCount(const QString &plugin, int days);
void EnterPython();
void LeavePython();

} // namespace Exd::CrashLog
