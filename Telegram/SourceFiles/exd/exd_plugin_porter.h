#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtGui/QImage>

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::PluginPorter {

enum class Mode {
	Deep,
	Code,
	None,
};

struct Event {
	enum class Type {
		User,
		Say,
		Thoughts,
		Row,
		Check,
		Report,
		Actions,
		Note,
	};
	enum class State {
		Run,
		Good,
		Warning,
		Bad,
		Plain,
	};
	Type type = Type::Row;
	State state = State::Plain;
	QString title;
	QString about;
	QString value;
	QString body;
	QJsonArray rows;
	std::vector<std::pair<QString, QImage>> shots;
	crl::time started = 0;
	int revision = 0;
};

struct Progress {
	bool running = false;
	bool failed = false;
	bool settings = false;
	int attempt = 0;
	int attempts = 1;
	QString status;
	QString path;
};

struct Info {
	int provider = 0;
	QString model;
	QString endpoint;
	bool local = false;
};

struct Job;

[[nodiscard]] bool Configured();
[[nodiscard]] bool ConfiguredFor(const QString &prefix);
[[nodiscard]] QString ModelFor(const QString &prefix);
void Complete(
	const QString &prefix,
	const QString &system,
	const QJsonArray &messages,
	Fn<void(QString answer, bool ok)> done);
[[nodiscard]] bool Suggested(const QJsonObject &info);
[[nodiscard]] Info CurrentInfo();

[[nodiscard]] Mode CurrentMode();
void SetMode(Mode mode);

[[nodiscard]] std::shared_ptr<Job> Create(
	const QString &path,
	const QJsonObject &prepared);
[[nodiscard]] QJsonObject Save(const std::shared_ptr<Job> &job);
[[nodiscard]] std::shared_ptr<Job> Restore(const QJsonObject &data);
void Greet(
	const std::shared_ptr<Job> &job,
	const QString &text,
	const QString &path);
void Send(const std::shared_ptr<Job> &job, const QString &text);
void Stop(const std::shared_ptr<Job> &job);
[[nodiscard]] const std::vector<Event> &Feed(
	const std::shared_ptr<Job> &job);
[[nodiscard]] const Progress &State(const std::shared_ptr<Job> &job);
[[nodiscard]] const QJsonObject &Prepared(const std::shared_ptr<Job> &job);
[[nodiscard]] rpl::producer<> Updates(const std::shared_ptr<Job> &job);

[[nodiscard]] bool CheckRequested(int argc, char *argv[]);
[[nodiscard]] int RunCheckProcess(int argc, char *argv[]);

[[nodiscard]] int ProvidersCount();
[[nodiscard]] QString DefaultModel(int provider);
[[nodiscard]] bool ProviderLocal(int provider);
[[nodiscard]] bool EndpointRequired(int provider);
[[nodiscard]] QString ChatEndpoint(const QString &address);

void Start(
	not_null<Window::SessionController*> controller,
	const QString &path);

} // namespace Exd::PluginPorter
