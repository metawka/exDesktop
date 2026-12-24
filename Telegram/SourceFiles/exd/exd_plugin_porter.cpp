#include "exd/exd_plugin_porter.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN
#include "base/timer.h"
#include "base/weak_qptr.h"
#include "exd/exd_views.h"
#include "exd/exd_config.h"
#include "exd/exd_plugins.h"
#include "exd/exd_plugins_ui.h"
#include "lang/lang_keys.h"
#include "settings.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/labels.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QProcess>
#include <QtCore/QTimer>
#include <QtWidgets/QLayout>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace Exd::PluginPorter {
namespace {

using Exd::Int;
using Exd::String;
using Exd::Plugins::Call;

constexpr auto kAgentAttempts = 4;

struct Provider {
	bool anthropic = false;
	QString endpoint;
	QString model;
	bool local = false;
	bool ollama = false;
};

const auto kProviders = std::array{
	Provider(),
	Provider{
		false,
		u"https://api.openai.com/v1/chat/completions"_q,
		u"gpt-4.1"_q,
		false },
	Provider{
		true,
		u"https://api.anthropic.com/v1/messages"_q,
		u"claude-sonnet-5-6"_q,
		false },
	Provider{
		false,
		u"https://openrouter.ai/api/v1/chat/completions"_q,
		u"openrouter/auto"_q,
		false },
	Provider{
		false,
		u"https://api.groq.com/openai/v1/chat/completions"_q,
		u"openai/gpt-oss-120b"_q,
		false },
	Provider{
		false,
		u"https://api.deepseek.com/chat/completions"_q,
		u"deepseek-chat"_q,
		false },
	Provider{
		false,
		u"http://localhost:11434/api/chat"_q,
		u"qwen2.5-coder:7b"_q,
		true,
		true },
	Provider{
		false,
		u"http://localhost:1234/v1/chat/completions"_q,
		QString(),
		true },
	Provider{
		false,
		QString(),
		QString(),
		true },
	Provider{
		false,
		u"https://generativelanguage.googleapis.com/v1beta/openai/chat/completions"_q,
		u"gemini-2.5-flash"_q,
		false },
};

struct Settings {
	Provider provider;
	QString key;
};

[[nodiscard]] QNetworkAccessManager *Network() {
	static const auto result = new QNetworkAccessManager(qApp);
	return result;
}

[[nodiscard]] int ProviderIndexFor(const QString &prefix) {
	return std::clamp(
		Int(prefix + u"_provider"_q),
		0,
		int(kProviders.size()) - 1);
}

[[nodiscard]] int ProviderIndex() {
	return ProviderIndexFor(u"port_llm"_q);
}

[[nodiscard]] QString NormalizeEndpoint(QString endpoint, bool anthropic) {
	endpoint = endpoint.trimmed();
	if (endpoint.isEmpty()) {
		return endpoint;
	}
	if (!endpoint.startsWith(u"http://"_q)
		&& !endpoint.startsWith(u"https://"_q)) {
		endpoint = u"http://"_q + endpoint;
	}
	while (endpoint.endsWith('/')) {
		endpoint.chop(1);
	}
	if (endpoint.endsWith(u"/api/chat"_q)) {
		return endpoint;
	}
	if (anthropic) {
		if (!endpoint.endsWith(u"/messages"_q)) {
			endpoint += endpoint.endsWith(u"/v1"_q)
				? u"/messages"_q
				: u"/v1/messages"_q;
		}
	} else if (!endpoint.endsWith(u"/chat/completions"_q)) {
		endpoint += u"/chat/completions"_q;
	}
	return endpoint;
}

[[nodiscard]] Settings SettingsFor(const QString &prefix) {
	auto result = Settings();
	result.provider = kProviders[ProviderIndexFor(prefix)];
	const auto endpoint = String(prefix + u"_endpoint"_q).trimmed();
	if (!endpoint.isEmpty()) {
		result.provider.endpoint = NormalizeEndpoint(
			endpoint,
			result.provider.anthropic);
		result.provider.ollama = result.provider.endpoint.endsWith(
			u"/api/chat"_q);
	}
	const auto model = String(prefix + u"_model"_q).trimmed();
	if (!model.isEmpty()) {
		result.provider.model = model;
	}
	result.key = String(prefix + u"_key"_q).trimmed();
	return result;
}

[[nodiscard]] Settings CurrentSettings() {
	return SettingsFor(u"port_llm"_q);
}

[[nodiscard]] QNetworkReply *Send(
		const Settings &settings,
		const QString &system,
		const QJsonArray &messages) {
	auto request = QNetworkRequest(QUrl(settings.provider.endpoint));
	request.setHeader(
		QNetworkRequest::ContentTypeHeader,
		u"application/json"_q);
	request.setTransferTimeout(settings.provider.local ? 900000 : 300000);
	auto body = QJsonObject();
	if (settings.provider.anthropic) {
		request.setRawHeader("x-api-key", settings.key.toUtf8());
		request.setRawHeader("anthropic-version", "2023-06-01");
		body = QJsonObject{
			{ u"model"_q, settings.provider.model },
			{ u"max_tokens"_q, 32000 },
			{ u"system"_q, system },
			{ u"messages"_q, messages },
		};
	} else {
		if (!settings.key.isEmpty()) {
			request.setRawHeader(
				"Authorization",
				"Bearer " + settings.key.toUtf8());
		}
		auto all = QJsonArray{ QJsonObject{
			{ u"role"_q, u"system"_q },
			{ u"content"_q, system },
		} };
		for (const auto &message : messages) {
			all.push_back(message);
		}
		body = QJsonObject{ { u"messages"_q, all } };
		if (!settings.provider.model.isEmpty()) {
			body.insert(u"model"_q, settings.provider.model);
		}
		if (settings.provider.ollama) {
			body.insert(u"stream"_q, false);
			body.insert(u"options"_q, QJsonObject{
				{ u"num_ctx"_q, 32768 },
				{ u"temperature"_q, 0.2 },
			});
		}
	}
	return Network()->post(
		request,
		QJsonDocument(body).toJson(QJsonDocument::Compact));
}

[[nodiscard]] QString ParseAnswer(
		const QByteArray &data,
		bool anthropic,
		QString *error) {
	const auto object = QJsonDocument::fromJson(data).object();
	auto result = QString();
	if (anthropic) {
		for (const auto &part : object.value(u"content"_q).toArray()) {
			const auto block = part.toObject();
			if (block.value(u"type"_q).toString() == u"text"_q) {
				result += block.value(u"text"_q).toString();
			}
		}
	} else if (object.contains(u"message"_q)) {
		result = object.value(u"message"_q).toObject().value(
			u"content"_q).toString();
	} else {
		result = object.value(u"choices"_q).toArray().at(0).toObject().value(
			u"message"_q).toObject().value(u"content"_q).toString();
	}
	if (result.isEmpty()) {
		auto value = object.value(u"error"_q);
		if (value.isArray()) {
			value = value.toArray().at(0).toObject().value(u"error"_q);
		}
		if (object.isEmpty()) {
			const auto list = QJsonDocument::fromJson(data).array();
			value = list.at(0).toObject().value(u"error"_q);
		}
		*error = value.isObject()
			? value.toObject().value(u"message"_q).toString()
			: value.toString();
	}
	return result;
}

[[nodiscard]] bool IsLimitError(const QString &error, int status) {
	const auto lower = error.toLower();
	return (status == 413)
		|| (status == 429)
		|| lower.contains(u"tokens per minute"_q)
		|| lower.contains(u"request too large"_q)
		|| lower.contains(u"rate limit"_q)
		|| lower.contains(u"rate_limit"_q)
		|| lower.contains(u"context length"_q)
		|| lower.contains(u"context_length"_q)
		|| lower.contains(u"maximum context"_q)
		|| lower.contains(u"quota"_q);
}

[[nodiscard]] QStringList Strings(const QJsonArray &list) {
	auto result = QStringList();
	for (const auto &value : list) {
		result.push_back(value.toString());
	}
	return result;
}

} // namespace

struct Job : std::enable_shared_from_this<Job> {
	Settings settings;
	QJsonObject prepared;
	QString path;
	QString system;
	QString context;
	QJsonArray messages;
	QPointer<QNetworkReply> reply;
	QPointer<QProcess> process;
	QString folder;
	std::vector<Event> feed;
	Progress progress;
	rpl::event_stream<> updates;
	base::Timer timer;
	QImage image;
	crl::time started = 0;
	crl::time requested = 0;
	int needRounds = 0;
	int modelTime = 0;
	int tokens = 0;
	int generation = 0;
	bool applied = false;
	bool images = true;
	bool original = false;
	QJsonObject log;
	QString logPath;
};

namespace {

using JobPtr = std::shared_ptr<Job>;
using Type = Event::Type;
using EventState = Event::State;

void Log(const JobPtr &job, const QString &type, QJsonObject data = {}) {
	if (job->logPath.isEmpty()) {
		return;
	}
	data.insert(u"type"_q, type);
	data.insert(
		u"time"_q,
		QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
	auto events = job->log.value(u"events"_q).toArray();
	events.push_back(data);
	job->log.insert(u"events"_q, events);
	auto file = QFile(job->logPath);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(job->log).toJson(QJsonDocument::Indented));
	}
}

void StartLog(const JobPtr &job) {
	const auto folder = cWorkingDir() + u"tdata/exd_port_logs/"_q;
	QDir().mkpath(folder);
	job->logPath = folder
		+ QDateTime::currentDateTime().toString(u"yyyyMMdd-HHmmss"_q)
		+ u"_"_q
		+ QFileInfo(job->path).completeBaseName()
		+ u".json"_q;
	job->log = QJsonObject{
		{ u"model"_q, job->settings.provider.model },
		{ u"endpoint"_q, job->settings.provider.endpoint },
		{ u"mode"_q, int(CurrentMode()) },
		{ u"system"_q, job->system },
		{ u"events"_q, QJsonArray() },
	};
}

// Feed
int Add(const JobPtr &job, Event event) {
	event.started = crl::now();
	event.revision = 1;
	job->feed.push_back(std::move(event));
	job->updates.fire({});
	return int(job->feed.size()) - 1;
}

void Change(const JobPtr &job, int index, Fn<void(Event&)> change) {
	auto &event = job->feed[index];
	change(event);
	++event.revision;
	job->updates.fire({});
}

void Say(const JobPtr &job, const QString &text) {
	if (!text.trimmed().isEmpty()) {
		Add(job, { .type = Type::Say, .body = text.trimmed() });
	}
}

void Status(const JobPtr &job, const QString &text) {
	job->progress.status = text;
	job->updates.fire({});
}

[[nodiscard]] QString Seconds(crl::time value) {
	const auto seconds = int(std::max(value, crl::time(0)) / 1000);
	return (seconds >= 60)
		? tr::lng_exd_port_minutes(
			tr::now,
			lt_minutes,
			QString::number(seconds / 60),
			lt_seconds,
			QString::number(seconds % 60))
		: tr::lng_exd_port_sec(
			tr::now,
			lt_seconds,
			QString::number(seconds));
}

void Finish(const JobPtr &job, bool failed, const QString &status) {
	job->progress.running = false;
	job->progress.failed = failed;
	job->timer.cancel();
	for (auto i = 0; i != int(job->feed.size()); ++i) {
		if (job->feed[i].state == EventState::Run) {
			Change(job, i, [](Event &event) {
				event.state = EventState::Warning;
				event.value = tr::lng_exd_port_stopped(tr::now);
			});
		}
	}
	Log(job, u"finish"_q, {
		{ u"failed"_q, failed },
		{ u"status"_q, status },
		{ u"path"_q, job->progress.path },
	});
	Status(job, status);
}

// Dialogue
void Push(const JobPtr &job, const QString &role, const QString &text) {
	auto &list = job->messages;
	if (!list.isEmpty()) {
		auto last = list.last().toObject();
		if (last.value(u"role"_q).toString() == role) {
			last.insert(
				u"content"_q,
				last.value(u"content"_q).toString() + u"\n\n"_q + text);
			list[list.size() - 1] = last;
			return;
		}
	}
	list.push_back(QJsonObject{
		{ u"role"_q, role },
		{ u"content"_q, text },
	});
}

[[nodiscard]] bool SupportsImages(const Settings &settings) {
	const auto &endpoint = settings.provider.endpoint;
	return settings.provider.anthropic
		|| endpoint.contains(u"api.openai.com"_q)
		|| endpoint.contains(u"generativelanguage.googleapis.com"_q);
}

[[nodiscard]] QJsonArray WithImage(const JobPtr &job) {
	auto result = job->messages;
	if (job->image.isNull()
		|| !job->images
		|| result.isEmpty()
		|| !SupportsImages(job->settings)) {
		return result;
	}
	auto bytes = QByteArray();
	auto buffer = QBuffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	job->image.save(&buffer, "PNG");
	const auto data = QString::fromLatin1(bytes.toBase64());
	auto last = result.last().toObject();
	const auto text = QJsonObject{
		{ u"type"_q, u"text"_q },
		{ u"text"_q, last.value(u"content"_q) },
	};
	const auto image = job->settings.provider.anthropic
		? QJsonObject{
			{ u"type"_q, u"image"_q },
			{ u"source"_q, QJsonObject{
				{ u"type"_q, u"base64"_q },
				{ u"media_type"_q, u"image/png"_q },
				{ u"data"_q, data },
			} },
		}
		: QJsonObject{
			{ u"type"_q, u"image_url"_q },
			{ u"image_url"_q, QJsonObject{
				{ u"url"_q, u"data:image/png;base64,"_q + data },
			} },
		};
	last.insert(u"content"_q, QJsonArray{ image, text });
	result[result.size() - 1] = last;
	return result;
}

void Request(const JobPtr &job);

// Report
void Deliver(const JobPtr &job, const QJsonObject &report) {
	const auto count = report.value(u"kept"_q).toArray().size()
		+ report.value(u"changed"_q).toArray().size()
		+ report.value(u"dropped"_q).toArray().size();
	if (!job->applied) {
		Say(job, tr::lng_exd_port_nothing(tr::now));
		if (count) {
			Add(job, {
				.type = Type::Report,
				.rows = QJsonArray{ report },
			});
		}
		Finish(job, false, tr::lng_exd_port_bar_nothing(tr::now));
		return;
	}
	const auto saved = Call(u"port_save"_q, QJsonObject{
		{ u"prepared"_q, job->prepared },
	}).toString();
	if (saved.isEmpty()) {
		Say(job, tr::lng_exd_plugins_install_failed(tr::now));
		Finish(job, true, tr::lng_exd_port_bar_failed(tr::now));
		return;
	}
	job->progress.path = saved;
	const auto deep = (CurrentMode() == Mode::Deep);
	Say(job, deep
		? tr::lng_exd_port_ready_deep(tr::now)
		: tr::lng_exd_port_ready_code(tr::now));
	if (count) {
		Add(job, { .type = Type::Report, .rows = QJsonArray{ report } });
	}
	Add(job, { .type = Type::Actions });
	auto note = tr::lng_exd_port_note(
		tr::now,
		lt_attempts,
		QString::number(std::max(job->progress.attempt, 1)),
		lt_time,
		Seconds(crl::now() - job->started));
	if (job->tokens) {
		note += ' ' + tr::lng_exd_port_tokens(
			tr::now,
			lt_value,
			QString::number(std::max(job->tokens / 1000, 1)));
	}
	Add(job, { .type = Type::Note, .body = note });
	Finish(job, false, tr::lng_exd_port_bar_done(tr::now));
}

void GiveUp(const JobPtr &job, const QJsonObject &report) {
	Say(job, tr::lng_exd_port_attempts_over(tr::now));
	if (job->applied) {
		const auto saved = Call(u"port_save"_q, QJsonObject{
			{ u"prepared"_q, job->prepared },
		}).toString();
		if (!saved.isEmpty()) {
			job->progress.path = saved;
			Add(job, { .type = Type::Actions });
		}
	}
	Finish(job, true, tr::lng_exd_port_bar_failed(tr::now));
}

// Snapshot
[[nodiscard]] QJsonObject Detached(QJsonObject node) {
	node.insert(
		u"id"_q,
		-1000000000. - std::abs(node.value(u"id"_q).toDouble()));
	node.remove(u"bitmap"_q);
	if (node.value(u"bg"_q).toObject().value(
			u"kind"_q).toString() == u"bitmap"_q) {
		node.remove(u"bg"_q);
	}
	auto children = QJsonArray();
	for (const auto &value : node.value(u"children"_q).toArray()) {
		auto child = value.toObject();
		child.insert(
			u"view"_q,
			Detached(child.value(u"view"_q).toObject()));
		children.push_back(child);
	}
	node.insert(u"children"_q, children);
	return node;
}

[[nodiscard]] QImage Snapshot(const QJsonObject &tree) {
	if (tree.isEmpty()) {
		return QImage();
	}
	auto holder = QWidget();
	const auto root = Exd::Views::Build(Detached(tree), &holder);
	if (!root) {
		return QImage();
	}
	const auto width = style::ConvertScale(420);
	const auto limit = style::ConvertScale(4000);
	const auto top = style::ConvertScale(12);
	root->setFixedWidth(width);
	if (const auto layout = root->layout()) {
		layout->activate();
	}
	const auto height = std::clamp(
		root->hasHeightForWidth()
			? root->heightForWidth(width)
			: root->sizeHint().height(),
		style::ConvertScale(40),
		limit);
	root->resize(width, height);
	holder.resize(width, height + 2 * top);
	root->move(0, top);
	root->show();
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		holder.size() * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(ratio);
	result.fill(st::boxBg->c);
	root->ensurePolished();
	root->render(
		&result,
		root->pos(),
		QRegion(),
		QWidget::DrawChildren);
	return result;
}

[[nodiscard]] QImage ModelImage(const QImage &full) {
	const auto limit = style::ConvertScale(900) * style::DevicePixelRatio();
	return (full.height() > limit)
		? full.copy(0, 0, full.width(), limit)
		: full;
}

// Detailed check
constexpr auto kCheckTimeout = 60000;

void LimitProcess(not_null<QProcess*> process) {
#ifdef Q_OS_WIN
	const auto handle = CreateJobObjectW(nullptr, nullptr);
	if (!handle) {
		return;
	}
	auto limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION();
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_ACTIVE_PROCESS
		| JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
		| JOB_OBJECT_LIMIT_PROCESS_MEMORY;
	limits.BasicLimitInformation.ActiveProcessLimit = 1;
	limits.ProcessMemoryLimit = SIZE_T(1024) * 1024 * 1024;
	SetInformationJobObject(
		handle,
		JobObjectExtendedLimitInformation,
		&limits,
		sizeof(limits));
	const auto target = OpenProcess(
		PROCESS_SET_QUOTA | PROCESS_TERMINATE,
		FALSE,
		DWORD(process->processId()));
	if (target) {
		AssignProcessToJobObject(handle, target);
		CloseHandle(target);
	}
	QObject::connect(process, &QObject::destroyed, [=] {
		CloseHandle(handle);
	});
#endif // Q_OS_WIN
}

[[nodiscard]] QString StepTitle(const QString &key) {
	return (key == u"load"_q)
		? tr::lng_exd_port_check_load(tr::now)
		: (key == u"hooks"_q)
		? tr::lng_exd_port_check_hooks(tr::now)
		: (key == u"menu"_q)
		? tr::lng_exd_port_check_menu(tr::now)
		: (key == u"settings"_q)
		? tr::lng_exd_port_check_settings(tr::now)
		: (key == u"windows"_q)
		? tr::lng_exd_port_check_windows(tr::now)
		: tr::lng_exd_port_check_unload(tr::now);
}

[[nodiscard]] QJsonArray CheckRows(const QJsonObject &result) {
	auto rows = QJsonArray();
	for (const auto &value : result.value(u"steps"_q).toArray()) {
		const auto step = value.toObject();
		const auto key = step.value(u"key"_q).toString();
		const auto errors = step.value(u"errors"_q).toArray();
		const auto count = step.value(u"count"_q).toInt();
		const auto missing = step.value(u"missing"_q).toArray();
		auto about = QStringList();
		for (const auto &error : errors) {
			const auto data = error.toObject();
			const auto line = data.value(u"line"_q).toInt();
			about.push_back(data.value(u"text"_q).toString()
				+ (line
					? (u" ("_q + tr::lng_exd_port_line(
						tr::now,
						lt_value,
						QString::number(line)) + ')')
					: QString()));
		}
		if (errors.isEmpty() && !missing.isEmpty()) {
			auto names = QStringList();
			for (const auto &name : missing) {
				names.push_back(name.toString());
			}
			about.push_back(tr::lng_exd_port_check_missing(
				tr::now,
				lt_value,
				names.mid(0, 6).join(u", "_q)
					+ (names.size() > 6 ? u"..."_q : QString())));
		}
		const auto idle = !count
			&& errors.isEmpty()
			&& missing.isEmpty()
			&& (key != u"load"_q)
			&& (key != u"unload"_q);
		rows.push_back(QJsonObject{
			{ u"title"_q, StepTitle(key) },
			{ u"about"_q, about.join('\n') },
			{ u"state"_q, int(!errors.isEmpty()
				? EventState::Bad
				: !missing.isEmpty()
				? EventState::Warning
				: EventState::Good) },
			{ u"value"_q, !errors.isEmpty()
				? tr::lng_exd_port_check_errors(
					tr::now,
					lt_value,
					QString::number(errors.size()))
				: idle
				? tr::lng_exd_port_check_none(tr::now)
				: (key == u"hooks"_q)
				? tr::lng_exd_port_check_part(
					tr::now,
					lt_value,
					QString::number(count),
					lt_total,
					QString::number(count + missing.size()))
				: (key == u"load"_q || key == u"unload"_q)
				? tr::lng_exd_port_check_fine(tr::now)
				: QString::number(count) },
		});
	}
	const auto speed = result.value(u"speed"_q).toObject();
	if (!speed.isEmpty()) {
		const auto worst = speed.value(u"worst"_q).toDouble();
		rows.push_back(QJsonObject{
			{ u"title"_q, tr::lng_exd_port_check_speed(tr::now) },
			{ u"about"_q, QString() },
			{ u"state"_q, int((worst > 100.)
				? EventState::Warning
				: EventState::Good) },
			{ u"value"_q, tr::lng_exd_port_ms(
				tr::now,
				lt_value,
				QString::number(worst, 'f', 1)) },
		});
	}
	return rows;
}

void RunCheck(
		const JobPtr &job,
		bool first,
		Fn<void(QString prompt, int errors)> done) {
	const auto folder = Call(u"port_stage"_q, QJsonObject{
		{ u"prepared"_q, job->prepared },
	}).toString();
	const auto index = Add(job, {
		.type = Type::Check,
		.state = EventState::Run,
		.title = first
			? tr::lng_exd_port_check_original(tr::now)
			: tr::lng_exd_port_check_title(tr::now),
	});
	Status(job, tr::lng_exd_port_status_check(tr::now));
	job->folder = folder;
	const auto process = new QProcess(qApp);
	job->process = process;
	auto environment = QProcessEnvironment();
	const auto system = QProcessEnvironment::systemEnvironment();
	for (const auto &name : {
			u"SystemRoot"_q,
			u"windir"_q,
			u"PATH"_q,
			u"LD_LIBRARY_PATH"_q,
			u"LANG"_q }) {
		if (system.contains(name)) {
			environment.insert(name, system.value(name));
		}
	}
	environment.insert(u"TEMP"_q, QDir::toNativeSeparators(folder));
	environment.insert(u"TMP"_q, QDir::toNativeSeparators(folder));
	environment.insert(u"TMPDIR"_q, folder);
	environment.insert(u"HOME"_q, folder);
	environment.insert(u"USERPROFILE"_q, QDir::toNativeSeparators(folder));
	environment.insert(u"QT_QPA_PLATFORM"_q, u"offscreen"_q);
	process->setProcessEnvironment(environment);
	process->setWorkingDirectory(folder);
	process->setStandardOutputFile(QProcess::nullDevice());
	process->setStandardErrorFile(QProcess::nullDevice());
	const auto weak = std::weak_ptr<Job>(job);
	const auto generation = job->generation;
	const auto finished = std::make_shared<bool>(false);
	const auto complete = [=] {
		if (std::exchange(*finished, true)) {
			return;
		}
		process->deleteLater();
		const auto strong = weak.lock();
		if (!strong || strong->generation != generation) {
			return;
		}
		const auto collected = Call(u"port_collect"_q, QJsonObject{
			{ u"folder"_q, folder },
			{ u"first"_q, first },
		}).toObject();
		const auto result = collected.value(u"result"_q).toObject();
		const auto errors = collected.value(u"errors"_q).toInt();
		Log(strong, u"check"_q, collected);
		auto shots = std::vector<std::pair<QString, QImage>>();
		for (const auto &value : result.value(u"scenes"_q).toArray()) {
			const auto scene = value.toObject();
			auto image = Snapshot(scene.value(u"tree"_q).toObject());
			if (!image.isNull() && shots.size() < 4) {
				shots.push_back({
					scene.value(u"title"_q).toString(),
					std::move(image),
				});
			}
		}
		strong->image = shots.empty()
			? QImage()
			: ModelImage(shots.front().second);
		Change(strong, index, [&](Event &event) {
			event.state = errors ? EventState::Bad : EventState::Good;
			event.rows = CheckRows(result);
			event.shots = std::move(shots);
			event.value = errors
				? tr::lng_exd_port_check_errors(
					tr::now,
					lt_value,
					QString::number(errors))
				: tr::lng_exd_port_check_passed(tr::now);
			if (result.isEmpty()) {
				event.about = tr::lng_exd_port_check_crashed(tr::now);
			}
		});
		done(collected.value(u"prompt"_q).toString(), errors);
	};
	QObject::connect(process, &QProcess::finished, process, complete);
	QObject::connect(
		process,
		&QProcess::errorOccurred,
		process,
		[=](QProcess::ProcessError error) {
			if (error == QProcess::FailedToStart) {
				complete();
			}
		});
	QObject::connect(process, &QProcess::started, process, [=] {
		LimitProcess(process);
	});
	QTimer::singleShot(kCheckTimeout, process, [=] { process->kill(); });
	process->start(
		cExeDir() + cExeName(),
		{ u"-exdportcheck"_q, folder });
}

// Model
void HandleAnswer(const JobPtr &job, const QString &answer, int thoughts) {
	const auto checked = Call(u"port_check"_q, QJsonObject{
		{ u"answer"_q, answer },
		{ u"prepared"_q, job->prepared },
		{ u"free"_q, CurrentMode() == Mode::None },
	}).toObject();
	auto brief = checked;
	brief.remove(u"current"_q);
	Log(job, u"answer"_q, brief);
	const auto text = checked.value(u"thoughts"_q).toString();
	Change(job, thoughts, [&](Event &event) {
		event.state = EventState::Plain;
		event.title = tr::lng_exd_port_thoughts(tr::now);
		event.value = Seconds(job->modelTime);
		event.body = text;
	});
	Push(job, u"assistant"_q, answer);
	if (checked.isEmpty()) {
		Say(job, tr::lng_exd_port_error_empty(tr::now));
		Finish(job, true, tr::lng_exd_port_bar_failed(tr::now));
		return;
	}
	const auto refuse = checked.value(u"refuse"_q).toString();
	if (!refuse.isEmpty()
		&& !checked.value(u"applied"_q).toBool()) {
		Say(job, refuse);
		Finish(job, false, job->progress.path.isEmpty()
			? tr::lng_exd_port_status_idle(tr::now)
			: tr::lng_exd_port_bar_done(tr::now));
		return;
	}
	const auto report = checked.value(u"report"_q).toObject();
	const auto need = checked.value(u"need"_q).toArray();
	if (!need.isEmpty()) {
		if (job->needRounds >= 3) {
			GiveUp(job, report);
			return;
		}
		++job->needRounds;
		--job->progress.attempt;
		auto sections = job->prepared.value(u"sections"_q).toArray();
		for (const auto &value : need) {
			sections.push_back(value);
		}
		job->prepared.insert(u"sections"_q, sections);
		Add(job, {
			.type = Type::Row,
			.state = EventState::Good,
			.title = tr::lng_exd_port_sections(tr::now),
			.about = Strings(need).join(u", "_q),
		});
		Push(job, u"user"_q, checked.value(u"fix"_q).toString());
		Request(job);
		return;
	}
	const auto errors = Strings(checked.value(u"errors"_q).toArray());
	if (!errors.isEmpty()) {
		Add(job, {
			.type = Type::Row,
			.state = EventState::Warning,
			.title = tr::lng_exd_port_rejected(tr::now),
			.value = tr::lng_exd_port_check_errors(
				tr::now,
				lt_value,
				QString::number(errors.size())),
			.body = errors.mid(0, 8).join('\n'),
		});
		if (job->progress.attempt >= job->progress.attempts) {
			GiveUp(job, report);
			return;
		}
		Push(job, u"user"_q, checked.value(u"fix"_q).toString());
		Request(job);
		return;
	}
	if (checked.value(u"nothing"_q).toBool()) {
		Deliver(job, report);
		return;
	}
	job->applied = true;
	job->prepared.insert(u"current"_q, checked.value(u"current"_q));
	Add(job, {
		.type = Type::Row,
		.state = EventState::Good,
		.title = tr::lng_exd_port_changed_code(tr::now),
		.about = tr::lng_exd_port_android_same(tr::now),
		.value = tr::lng_exd_port_lines(
			tr::now,
			lt_value,
			QString::number(checked.value(u"added"_q).toInt())),
		.body = checked.value(u"diff"_q).toString(),
	});
	if (CurrentMode() != Mode::Deep) {
		Deliver(job, report);
		return;
	}
	RunCheck(job, false, [=](QString prompt, int count) {
		if (!count) {
			Deliver(job, report);
			return;
		}
		if (job->progress.attempt >= job->progress.attempts) {
			GiveUp(job, report);
			return;
		}
		Push(job, u"user"_q, prompt);
		Request(job);
	});
}

void Request(const JobPtr &job) {
	++job->progress.attempt;
	job->requested = crl::now();
	const auto fixing = (job->progress.attempt > 1);
	const auto thoughts = Add(job, {
		.type = Type::Thoughts,
		.state = EventState::Run,
		.title = fixing
			? tr::lng_exd_port_thinking_fix(
				tr::now,
				lt_attempt,
				QString::number(job->progress.attempt),
				lt_total,
				QString::number(job->progress.attempts))
			: tr::lng_exd_port_thinking(tr::now),
	});
	Status(job, tr::lng_exd_port_status_model(tr::now));
	const auto messages = WithImage(job);
	const auto reply = Send(job->settings, job->system, messages);
	job->reply = reply;
	const auto weak = std::weak_ptr<Job>(job);
	const auto generation = job->generation;
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		reply->deleteLater();
		const auto job = weak.lock();
		if (!job || job->generation != generation) {
			return;
		}
		job->modelTime = int(crl::now() - job->requested);
		const auto data = reply->readAll();
		const auto status = reply->attribute(
			QNetworkRequest::HttpStatusCodeAttribute).toInt();
		auto error = QString();
		const auto answer = ParseAnswer(
			data,
			job->settings.provider.anthropic,
			&error);
		const auto usage = QJsonDocument::fromJson(data).object().value(
			u"usage"_q).toObject();
		job->tokens += usage.value(u"total_tokens"_q).toInt(
			usage.value(u"input_tokens"_q).toInt()
				+ usage.value(u"output_tokens"_q).toInt());
		Log(job, u"response"_q, {
			{ u"http"_q, status },
			{ u"elapsed_ms"_q, job->modelTime },
			{ u"answer"_q, answer },
			{ u"error"_q, error },
		});
		if (!answer.isEmpty()) {
			HandleAnswer(job, answer, thoughts);
			return;
		}
		if (status == 400 && job->images && !job->image.isNull()) {
			job->images = false;
			--job->progress.attempt;
			Change(job, thoughts, [](Event &event) {
				event = { .type = Type::Note, .revision = event.revision };
			});
			Request(job);
			return;
		}
		if (error.isEmpty()) {
			error = (reply->error() != QNetworkReply::NoError)
				? reply->errorString()
				: tr::lng_exd_port_error_empty(tr::now);
		}
		const auto limit = IsLimitError(error, status);
		Change(job, thoughts, [&](Event &event) {
			event.type = Type::Row;
			event.state = EventState::Bad;
			event.title = tr::lng_exd_port_error_model(tr::now);
			event.about = error.left(600);
			event.value = status
				? tr::lng_exd_port_error_code(
					tr::now,
					lt_value,
					QString::number(status))
				: QString();
		});
		Say(job, limit
			? tr::lng_exd_port_error_limit(tr::now)
			: tr::lng_exd_port_error_retry(tr::now));
		job->progress.settings = true;
		Finish(job, true, tr::lng_exd_port_bar_failed(tr::now));
	});
}

} // namespace

Mode CurrentMode() {
	return Mode(std::clamp(Int(u"port_check_mode"_q), 0, 2));
}

void SetMode(Mode mode) {
	Config::Instance().setInt(u"port_check_mode"_q, int(mode));
}

JobPtr Create(const QString &path, const QJsonObject &prepared) {
	const auto job = std::make_shared<Job>();
	job->path = path;
	job->system = prepared.value(u"system"_q).toString();
	job->context = prepared.value(u"user"_q).toString();
	job->prepared = prepared;
	job->prepared.remove(u"system"_q);
	job->prepared.remove(u"user"_q);
	job->progress.status = tr::lng_exd_port_status_idle(tr::now);
	return job;
}

QJsonObject Save(const JobPtr &job) {
	auto feed = QJsonArray();
	for (const auto &event : job->feed) {
		auto shots = QJsonArray();
		for (const auto &[title, image] : event.shots) {
			auto bytes = QByteArray();
			auto buffer = QBuffer(&bytes);
			buffer.open(QIODevice::WriteOnly);
			image.save(&buffer, "PNG");
			shots.push_back(QJsonObject{
				{ u"title"_q, title },
				{ u"ratio"_q, image.devicePixelRatio() },
				{ u"data"_q, QString::fromLatin1(bytes.toBase64()) },
			});
		}
		feed.push_back(QJsonObject{
			{ u"type"_q, int(event.type) },
			{ u"state"_q, int(event.state) },
			{ u"title"_q, event.title },
			{ u"about"_q, event.about },
			{ u"value"_q, event.value },
			{ u"body"_q, event.body },
			{ u"rows"_q, event.rows },
			{ u"shots"_q, shots },
		});
	}
	return QJsonObject{
		{ u"version"_q, 1 },
		{ u"source"_q, job->path },
		{ u"system"_q, job->system },
		{ u"context"_q, job->context },
		{ u"prepared"_q, job->prepared },
		{ u"messages"_q, job->messages },
		{ u"feed"_q, feed },
		{ u"original"_q, job->original },
		{ u"applied"_q, job->applied },
		{ u"tokens"_q, job->tokens },
		{ u"attempt"_q, job->progress.attempt },
		{ u"running"_q, job->progress.running },
		{ u"failed"_q, job->progress.failed },
		{ u"status"_q, job->progress.status },
		{ u"path"_q, job->progress.path },
	};
}

JobPtr Restore(const QJsonObject &data) {
	if (data.value(u"version"_q).toInt() != 1) {
		return nullptr;
	}
	const auto job = std::make_shared<Job>();
	const auto running = data.value(u"running"_q).toBool();
	job->path = data.value(u"source"_q).toString();
	job->system = data.value(u"system"_q).toString();
	job->context = data.value(u"context"_q).toString();
	job->prepared = data.value(u"prepared"_q).toObject();
	job->messages = data.value(u"messages"_q).toArray();
	job->original = data.value(u"original"_q).toBool();
	job->applied = data.value(u"applied"_q).toBool();
	job->tokens = data.value(u"tokens"_q).toInt();
	job->progress.attempt = data.value(u"attempt"_q).toInt();
	job->progress.failed = running || data.value(u"failed"_q).toBool();
	job->progress.status = running
		? tr::lng_exd_port_status_stopped(tr::now)
		: data.value(u"status"_q).toString();
	job->progress.path = data.value(u"path"_q).toString();
	for (const auto &value : data.value(u"feed"_q).toArray()) {
		const auto object = value.toObject();
		auto event = Event{
			.type = Type(std::clamp(
				object.value(u"type"_q).toInt(),
				0,
				int(Type::Note))),
			.state = EventState(std::clamp(
				object.value(u"state"_q).toInt(),
				0,
				int(EventState::Plain))),
			.title = object.value(u"title"_q).toString(),
			.about = object.value(u"about"_q).toString(),
			.value = object.value(u"value"_q).toString(),
			.body = object.value(u"body"_q).toString(),
			.rows = object.value(u"rows"_q).toArray(),
			.revision = 1,
		};
		if (event.state == EventState::Run) {
			event.state = EventState::Warning;
			event.value = tr::lng_exd_port_stopped(tr::now);
		}
		if (event.type == Type::Report && event.rows.isEmpty()) {
			continue;
		}
		for (const auto &value : object.value(u"shots"_q).toArray()) {
			const auto shot = value.toObject();
			auto image = QImage::fromData(QByteArray::fromBase64(
				shot.value(u"data"_q).toString().toLatin1()));
			if (!image.isNull()) {
				image.setDevicePixelRatio(
					std::max(shot.value(u"ratio"_q).toDouble(), 1.));
				event.shots.emplace_back(
					shot.value(u"title"_q).toString(),
					std::move(image));
			}
		}
		job->feed.push_back(std::move(event));
	}
	return job;
}

void Greet(const JobPtr &job, const QString &text, const QString &path) {
	job->progress.path = path;
	job->progress.status = tr::lng_exd_port_bar_done(tr::now);
	Say(job, text);
	Add(job, { .type = Type::Actions });
}

void Send(const JobPtr &job, const QString &text) {
	if (!job || job->progress.running) {
		return;
	}
	const auto wish = text.trimmed();
	const auto first = !job->original;
	job->settings = CurrentSettings();
	job->progress.running = true;
	job->progress.failed = false;
	job->progress.settings = false;
	job->progress.attempt = 0;
	job->progress.attempts = kAgentAttempts;
	job->needRounds = 0;
	job->started = crl::now();
	if (job->logPath.isEmpty()) {
		StartLog(job);
	}
	const auto weak = std::weak_ptr<Job>(job);
	job->timer.setCallback([=] {
		if (const auto strong = weak.lock()) {
			for (auto i = 0; i != int(strong->feed.size()); ++i) {
				if (strong->feed[i].state == EventState::Run) {
					Change(strong, i, [](Event &event) {
						event.value = Seconds(crl::now() - event.started);
					});
				}
			}
		}
	});
	job->timer.callEach(1000);
	Add(job, {
		.type = Type::User,
		.body = !wish.isEmpty()
			? wish
			: tr::lng_exd_port_first_message(
				tr::now,
				lt_name,
				job->prepared.value(u"name"_q).toString()),
	});
	if (!first) {
		Push(job, u"user"_q, wish.isEmpty()
			? u"Continue."_q
			: (u"Message from the user: "_q + wish));
		Request(job);
		return;
	}
	const auto begin = [=](const QString &result) {
		job->original = true;
		Push(job, u"user"_q, job->context
			+ result
			+ (wish.isEmpty()
				? QString()
				: (u"\n\nWish of the user: "_q + wish)));
		Request(job);
	};
	if (CurrentMode() == Mode::Deep) {
		RunCheck(job, true, [=](QString prompt, int) {
			begin(prompt);
		});
	} else {
		begin(QString());
	}
}

void Stop(const JobPtr &job) {
	if (!job || !job->progress.running) {
		return;
	}
	++job->generation;
	if (job->reply) {
		job->reply->abort();
	}
	if (job->process) {
		job->process->kill();
	}
	Finish(job, true, tr::lng_exd_port_status_stopped(tr::now));
}

const std::vector<Event> &Feed(const JobPtr &job) {
	return job->feed;
}

const Progress &State(const JobPtr &job) {
	return job->progress;
}

const QJsonObject &Prepared(const JobPtr &job) {
	return job->prepared;
}

rpl::producer<> Updates(const JobPtr &job) {
	return job->updates.events();
}

bool CheckRequested(int argc, char *argv[]) {
	return (argc == 3) && !strcmp(argv[1], "-exdportcheck");
}

int RunCheckProcess(int argc, char *argv[]) {
	const auto app = QCoreApplication(argc, argv);
	const auto folder = QCoreApplication::arguments().value(2);
	return Exd::Plugins::RunPortCheck(
		QCoreApplication::applicationDirPath() + '/',
		folder);
}

Info CurrentInfo() {
	const auto index = ProviderIndex();
	const auto settings = CurrentSettings();
	return {
		.provider = index,
		.model = settings.provider.model,
		.endpoint = settings.provider.endpoint,
		.local = settings.provider.local,
	};
}

bool Configured() {
	const auto index = ProviderIndex();
	if (!index) {
		return false;
	}
	const auto settings = CurrentSettings();
	if (settings.provider.endpoint.isEmpty()) {
		return false;
	}
	return settings.provider.local || !settings.key.isEmpty();
}

bool ConfiguredFor(const QString &prefix) {
	if (!ProviderIndexFor(prefix)) {
		return false;
	}
	const auto settings = SettingsFor(prefix);
	if (settings.provider.endpoint.isEmpty()) {
		return false;
	}
	return settings.provider.local || !settings.key.isEmpty();
}

QString ModelFor(const QString &prefix) {
	const auto settings = SettingsFor(prefix);
	return settings.provider.model.isEmpty()
		? QUrl(settings.provider.endpoint).host()
		: settings.provider.model;
}

void Complete(
		const QString &prefix,
		const QString &system,
		const QJsonArray &messages,
		Fn<void(QString answer, bool ok)> done) {
	const auto settings = SettingsFor(prefix);
	auto list = messages;
	if (settings.provider.anthropic) {
		auto fixed = QJsonArray();
		for (const auto &value : messages) {
			auto object = value.toObject();
			if (object.value(u"role"_q).toString() == u"system"_q) {
				continue;
			}
			fixed.push_back(object);
		}
		list = fixed;
	}
	const auto reply = Send(settings, system, list);
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		reply->deleteLater();
		const auto data = reply->readAll();
		auto error = QString();
		const auto answer = ParseAnswer(
			data,
			settings.provider.anthropic,
			&error);
		if (!answer.trimmed().isEmpty()) {
			done(answer.trimmed(), true);
		} else {
			done(error.isEmpty() ? reply->errorString() : error, false);
		}
	});
}

bool Suggested(const QJsonObject &info) {
	const auto compat = info.value(u"compat"_q).toObject();
	const auto partial = compat.value(u"parsed"_q).toBool()
		&& (compat.value(u"level"_q).toString() != u"full"_q);
	return (partial || !info.value(u"desktop"_q).toBool())
		&& ((info.value(u"format"_q).toString() != u"elyx"_q)
			|| info.value(u"has_dex"_q).toBool());
}

int ProvidersCount() {
	return int(kProviders.size());
}

QString DefaultModel(int provider) {
	return (provider >= 0 && provider < int(kProviders.size()))
		? kProviders[provider].model
		: QString();
}

QString ChatEndpoint(const QString &address) {
	return NormalizeEndpoint(address, false);
}

bool EndpointRequired(int provider) {
	return (provider > 0 && provider < int(kProviders.size()))
		&& kProviders[provider].endpoint.isEmpty();
}

bool ProviderLocal(int provider) {
	return (provider >= 0 && provider < int(kProviders.size()))
		&& kProviders[provider].local;
}

void Start(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	Exd::Plugins::ShowPortSetupBox(controller, path);
}

} // namespace Exd::PluginPorter
