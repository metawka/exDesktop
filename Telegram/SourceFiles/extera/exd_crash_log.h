#pragma once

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

void Note(const char *format, ...);
void NoteRequest(unsigned id);
void SetPluginContext(const QString &method, const QString &plugin);
void EnterPython();
void LeavePython();

} // namespace Exd::CrashLog
