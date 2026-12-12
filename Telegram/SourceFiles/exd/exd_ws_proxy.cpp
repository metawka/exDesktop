#include "exd/exd_ws_proxy.h"

#include "exd/exd_config.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "mtproto/mtproto_proxy_data.h"
#include "base/timer.h"
#include "platform/platform_specific.h"

#include <QtCore/QProcess>
#include <QtCore/QFile>
#include <QtCore/QStandardPaths>
#include <QtCore/QRandomGenerator>
#include <QtCore/QRegularExpression>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

namespace Exd::WsProxy {
namespace {

constexpr auto kDefaultPort = 1443;
constexpr auto kPortAttempts = 20;
constexpr auto kRestartDelay = crl::time(3000);
constexpr auto kMaxRestarts = 5;

struct State {
	QProcess *process = nullptr;
	MTP::ProxyData proxy;
	std::unique_ptr<base::Timer> restartTimer;
	std::unique_ptr<base::Timer> readyTimer;
	crl::time readySince = 0;
	int restarts = 0;
	bool stopping = false;
	bool slowCheck = false;
};

State &Instance() {
	static auto result = State();
	return result;
}

[[nodiscard]] QString PythonDir() {
#ifdef Q_OS_MAC
	const auto resources = cExeDir() + u"../Resources/python/"_q;
	if (QFile::exists(resources + u"tgws/exd_tgws.py"_q)) {
		return resources;
	}
#endif
	return cExeDir() + u"python/"_q;
}

[[nodiscard]] QString Interpreter() {
#ifdef Q_OS_WIN
	return PythonDir() + u"pythonw.exe"_q;
#else
	const auto bundled = PythonDir() + u"bin/python3"_q;
	if (QFile::exists(bundled)) {
		return bundled;
	}
	const auto system = QStandardPaths::findExecutable(u"python3"_q);
	return system.isEmpty() ? bundled : system;
#endif
}

[[nodiscard]] QString Script() {
	return PythonDir() + u"tgws/exd_tgws.py"_q;
}

[[nodiscard]] QString Secret() {
	auto secret = Exd::String(u"ws_proxy_secret"_q);
	if (secret.size() != 32) {
		auto bytes = QByteArray(16, Qt::Uninitialized);
		QRandomGenerator::system()->fillRange(
			reinterpret_cast<quint32*>(bytes.data()),
			bytes.size() / int(sizeof(quint32)));
		secret = QString::fromLatin1(bytes.toHex());
		Exd::Config::Instance().setString(u"ws_proxy_secret"_q, secret);
	}
	return secret;
}

[[nodiscard]] bool PortFree(int port) {
	auto server = QTcpServer();
	return server.listen(QHostAddress::LocalHost, port);
}

[[nodiscard]] int ChoosePort() {
	const auto saved = Exd::Int(u"ws_proxy_port"_q);
	const auto start = saved ? saved : kDefaultPort;
	for (auto i = 0; i != kPortAttempts; ++i) {
		if (PortFree(start + i)) {
			Exd::Config::Instance().setInt(u"ws_proxy_port"_q, start + i);
			return start + i;
		}
	}
	return start;
}

[[nodiscard]] bool IsOurs(const MTP::ProxyData &proxy) {
	return proxy.type == MTP::ProxyData::Type::Mtproto
		&& proxy.host == u"127.0.0.1"_q
		&& proxy.password.contains(Secret());
}

void Launch();

void DisableOurs() {
	if (!Core::IsAppLaunched() || Core::Quitting()) {
		return;
	}
	const auto &settings = Core::App().settings().proxy();
	if (settings.isEnabled() && IsOurs(settings.selected())) {
		Core::App().setCurrentProxy(
			settings.selected(),
			MTP::ProxyData::Settings::Disabled);
	}
}

void CheckReady() {
	auto &state = Instance();
	if (!state.process) {
		return;
	}
	if (!state.slowCheck
		&& crl::now() - state.readySince > crl::time(60000)) {
		state.slowCheck = true;
		state.readyTimer->callEach(5000);
	}
	const auto socket = new QTcpSocket(qApp);
	const auto process = state.process;
	QObject::connect(socket, &QTcpSocket::connected, [=] {
		socket->abort();
		socket->deleteLater();
		auto &state = Instance();
		if (state.process != process || state.stopping) {
			return;
		}
		state.readyTimer->cancel();
		state.restarts = 0;
		Core::App().setCurrentProxy(
			state.proxy,
			MTP::ProxyData::Settings::Enabled);
	});
	QObject::connect(socket, &QTcpSocket::errorOccurred, [=] {
		socket->deleteLater();
	});
	socket->connectToHost(u"127.0.0.1"_q, quint16(state.proxy.port));
}

void ScheduleRestart() {
	auto &state = Instance();
	if (state.stopping || !Enabled()) {
		return;
	} else if (state.restarts >= kMaxRestarts) {
		const auto &settings = Core::App().settings().proxy();
		if (settings.isEnabled() && IsOurs(settings.selected())) {
			Core::App().setCurrentProxy(
				settings.selected(),
				MTP::ProxyData::Settings::Disabled);
		}
		return;
	}
	++state.restarts;
	if (!state.restartTimer) {
		state.restartTimer = std::make_unique<base::Timer>([] { Launch(); });
	}
	state.restartTimer->callOnce(kRestartDelay);
}

void Launch() {
	auto &state = Instance();
	if (state.process || !Available()) {
		return;
	}
	state.stopping = false;
	const auto port = ChoosePort();
	const auto secret = Secret();
	state.proxy = MTP::ProxyData();
	state.proxy.type = MTP::ProxyData::Type::Mtproto;
	state.proxy.host = u"127.0.0.1"_q;
	state.proxy.port = uint32(port);
	const auto fakeTls = Exd::String(u"ws_proxy_fake_tls"_q).trimmed();
	state.proxy.password = fakeTls.isEmpty()
		? (u"dd"_q + secret)
		: (u"ee"_q + secret + QString::fromLatin1(fakeTls.toUtf8().toHex()));
	auto extra = QStringList();
	const auto list = [](const QString &key) {
		return Exd::String(key).split(
			QRegularExpression(u"[\\s,;]+"_q),
			Qt::SkipEmptyParts);
	};
	for (const auto &dc : list(u"ws_proxy_dc_ip"_q)) {
		extra << u"--dc-ip"_q << dc;
	}
	extra << u"--buf-kb"_q
		<< QString::number(std::clamp(
			Exd::Int(u"ws_proxy_buf_kb"_q),
			4,
			65536));
	extra << u"--pool-size"_q
		<< QString::number(std::clamp(
			Exd::Int(u"ws_proxy_pool"_q),
			0,
			64));
	if (!Exd::Bool(u"ws_proxy_cf"_q)) {
		extra << u"--no-cfproxy"_q;
	}
	for (const auto &domain : list(u"ws_proxy_cf_domain"_q)) {
		extra << u"--cfproxy-domain"_q << domain;
	}
	for (const auto &domain : list(u"ws_proxy_cf_worker"_q)) {
		extra << u"--cfproxy-worker-domain"_q << domain;
	}
	if (!Exd::Bool(u"ws_proxy_h2"_q)) {
		extra << u"--no-h2"_q;
	}
	if (!Exd::Bool(u"ws_proxy_secure"_q)) {
		extra << u"--no-secure"_q;
	}
	if (!fakeTls.isEmpty()) {
		extra << u"--fake-tls-domain"_q << fakeTls;
	}
	if (Exd::Bool(u"ws_proxy_log"_q)) {
		extra << u"--log-file"_q << (cWorkingDir() + u"tdata/tgws.log"_q);
	}

	const auto process = new QProcess(qApp);
	state.process = process;
	process->setWorkingDirectory(PythonDir());
#ifndef Q_OS_WIN
	auto environment = QProcessEnvironment::systemEnvironment();
	environment.insert(u"EXD_TGWS_LIB"_q, psAppDataPath() + u"tgws-lib"_q);
	process->setProcessEnvironment(environment);
#endif
	process->setProgram(Interpreter());
	process->setArguments(QStringList{
		u"-I"_q,
		Script(),
		QString::number(QCoreApplication::applicationPid()),
		u"--port"_q,
		QString::number(port),
		u"--secret"_q,
		secret,
	} + extra);
	process->setStandardOutputFile(QProcess::nullDevice());
	process->setStandardErrorFile(QProcess::nullDevice());
	QObject::connect(process, &QProcess::started, [=] {
		auto &state = Instance();
		if (!state.readyTimer) {
			state.readyTimer = std::make_unique<base::Timer>([] {
				CheckReady();
			});
		}
		state.readySince = crl::now();
		state.slowCheck = false;
		state.readyTimer->callEach(500);
	});
	QObject::connect(
		process,
		&QProcess::finished,
		[=](int, QProcess::ExitStatus) {
			auto &state = Instance();
			if (state.process == process) {
				state.process = nullptr;
				process->deleteLater();
				if (state.readyTimer) {
					state.readyTimer->cancel();
				}
				if (!Core::IsAppLaunched() || state.stopping) {
					return;
				}
				DisableOurs();
				ScheduleRestart();
			}
		});
	QObject::connect(
		process,
		&QProcess::errorOccurred,
		[=](QProcess::ProcessError error) {
			if (error != QProcess::FailedToStart) {
				return;
			}
			auto &state = Instance();
			if (state.process == process) {
				state.process = nullptr;
				process->deleteLater();
				if (state.readyTimer) {
					state.readyTimer->cancel();
				}
				DisableOurs();
			}
		});
	process->start();
}

void Stop() {
	auto &state = Instance();
	state.stopping = true;
	if (state.restartTimer) {
		state.restartTimer->cancel();
	}
	if (const auto process = base::take(state.process)) {
		process->kill();
		process->waitForFinished(1000);
		process->deleteLater();
	}
	const auto &settings = Core::App().settings().proxy();
	if (settings.isEnabled() && IsOurs(settings.selected())) {
		Core::App().setCurrentProxy(
			settings.selected(),
			MTP::ProxyData::Settings::Disabled);
	}
}

} // namespace

bool Available() {
	return QFile::exists(Interpreter()) && QFile::exists(Script());
}

bool Enabled() {
	return Available() && Exd::Bool(u"ws_proxy"_q);
}

void Start() {
	if (Enabled()) {
		Instance().restarts = 0;
		Launch();
	} else {
		DisableOurs();
	}
}

void Restart() {
	if (Enabled()) {
		Stop();
		Instance().restarts = 0;
		Launch();
	}
}

void SetEnabled(bool enabled) {
	Exd::Config::Instance().setBool(u"ws_proxy"_q, enabled);
	if (enabled) {
		Start();
	} else {
		Stop();
	}
}

} // namespace Exd::WsProxy
