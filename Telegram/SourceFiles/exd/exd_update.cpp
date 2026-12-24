#include "exd/exd_update.h"
#include "core/application.h"
#include "exd/exd_config.h"
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QProcess>
#include <QtCore/QStorageInfo>
#include <QtCore/QCryptographicHash>
#include <QtCore/QUuid>
#include <QtCore/QSysInfo>
#include <QtCore/QFileInfo>
#include <QtCore/QDateTime>

#include "base/timer.h"
#include "core/version.h"
#include "ui/basic_click_handlers.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace Exd::Update {
namespace {

constexpr auto kExdBase = AppVersionStr;
constexpr auto kExdBaseNumber = AppVersion;
constexpr auto kExdBuild = 1;
constexpr auto kExdSuffix = "";
constexpr auto kCheckInterval = 6 * 60 * 60 * crl::time(1000);
constexpr auto kFirstCheckDelay = 10 * crl::time(1000);

struct State {
	QNetworkAccessManager *manager = nullptr;
	rpl::variable<bool> available = false;
	QString version;
	QString url;
	QString assetUrl;
	QString assetName;
	QString assetDigest;
	qint64 assetSize = 0;
	QString downloaded;
	QString notes;
	QDateTime published;
	bool prerelease = false;
	bool newer = false;
	rpl::variable<float64> progress = -1.;
	bool downloading = false;
	bool installAfterDownload = false;
	std::unique_ptr<base::Timer> timer;
};

State &Instance() {
	static auto result = State();
	return result;
}

[[nodiscard]] std::vector<int> Parse(QString version) {
	if (version.startsWith('v') || version.startsWith('V')) {
		version = version.mid(1);
	}
	auto result = std::vector<int>();
	auto stable = 1;
	for (const auto &part : version.split('.')) {
		auto digits = QString();
		auto index = 0;
		for (; index != part.size(); ++index) {
			if (!part[index].isDigit()) {
				break;
			}
			digits += part[index];
		}
		if (index != part.size()) {
			stable = 0;
		}
		result.push_back(digits.toInt());
	}
	result.resize(4);
	result.push_back(stable);
	return result;
}

[[nodiscard]] std::vector<int> Current() {
	auto result = Parse(QString::fromLatin1(kExdBase));
	result.resize(3);
	result.push_back(kExdBuild);
	result.push_back(QByteArray(kExdSuffix).isEmpty() ? 1 : 0);
	return result;
}

enum class Kind {
	None,
	Setup,
	Portable,
	Linux,
	Mac,
};

[[maybe_unused]] [[nodiscard]] bool Installed() {
	return QFile::exists(
		QCoreApplication::applicationDirPath() + u"/unins000.exe"_q);
}

[[nodiscard]] Kind CurrentKind() {
#if defined Q_OS_WIN
	return Installed() ? Kind::Setup : Kind::Portable;
#elif defined Q_OS_MAC
	return Kind::Mac;
#elif defined Q_OS_LINUX
	return Kind::Linux;
#else
	return Kind::None;
#endif
}

[[nodiscard]] QString BundlePath() {
	return QDir(QCoreApplication::applicationDirPath() + u"/../.."_q)
		.canonicalPath();
}

[[nodiscard]] QString TargetPath() {
	switch (CurrentKind()) {
	case Kind::Setup:
	case Kind::Portable:
	case Kind::Linux:
		return QCoreApplication::applicationDirPath();
	case Kind::Mac: {
		const auto bundle = BundlePath();
		return bundle.endsWith(u".app"_q) ? bundle : QString();
	}
	case Kind::None: break;
	}
	return QString();
}

[[nodiscard]] bool Writable() {
	const auto kind = CurrentKind();
	if (kind == Kind::Setup) {
		return true;
	}
	const auto target = TargetPath();
	if (target.isEmpty()) {
		return false;
	}
	const auto check = (kind == Kind::Mac)
		? QFileInfo(target).absolutePath()
		: target;
	return QFileInfo(check).isWritable();
}

[[nodiscard]] bool AssetMatches(const QString &name) {
	switch (CurrentKind()) {
	case Kind::Setup:
		return name.startsWith(u"exDesktop-setup-x64"_q)
			&& name.endsWith(u".exe"_q);
	case Kind::Portable:
		return name.startsWith(u"exDesktop-portable-x64."_q)
			&& name.endsWith(u".zip"_q);
	case Kind::Linux:
		return name.startsWith(u"exDesktop-linux-x64."_q)
			&& name.endsWith(u".tar.gz"_q);
	case Kind::Mac: {
		const auto arch = (QSysInfo::buildCpuArchitecture() == u"arm64"_q)
			? u"arm64"_q
			: u"x64"_q;
		return name.startsWith(u"exDesktop-macos-"_q + arch + '.')
			&& name.endsWith(u".zip"_q);
	}
	case Kind::None: break;
	}
	return false;
}

[[nodiscard]] bool Installable() {
	return (CurrentKind() != Kind::None)
		&& !Instance().assetUrl.isEmpty()
		&& Writable();
}

[[nodiscard]] QString FileDigest(const QString &path) {
	auto file = QFile(path);
	if (!file.open(QIODevice::ReadOnly)) {
		return QString();
	}
	auto hash = QCryptographicHash(QCryptographicHash::Sha256);
	if (!hash.addData(&file)) {
		return QString();
	}
	return QString::fromLatin1(hash.result().toHex());
}

void Verify(const QString &path, Fn<void(bool)> done) {
	const auto digest = Instance().assetDigest;
	if (digest.isEmpty()) {
		done(false);
		return;
	}
	crl::async([=] {
		const auto ok = (FileDigest(path) == digest);
		crl::on_main([=] {
			done(ok);
		});
	});
}

[[nodiscard]] QString Quoted(QString value, bool shell) {
	if (shell) {
		value.replace(u"'"_q, u"'\\''"_q);
	} else {
		value.replace(u"'"_q, u"''"_q);
	}
	return '\'' + value + '\'';
}

[[nodiscard]] bool WriteScript(const QString &path, const QString &text) {
	auto file = QFile(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	file.write(text.toUtf8());
	file.close();
	return true;
}

constexpr auto kMaxAttempts = 2;
constexpr auto kSpaceFactor = 6;
constexpr auto kCleanAge = 15 * 60;

[[nodiscard]] QString UpdatesFolder() {
	return QDir::tempPath() + u"/exDesktop/update"_q;
}

void CleanUpdates(const QString &keep = QString()) {
	const auto now = QDateTime::currentDateTime();
	const auto list = QDir(UpdatesFolder()).entryInfoList(
		QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
	for (const auto &info : list) {
		if (QUuid(u"{"_q + info.fileName() + u"}"_q).isNull()
			|| info.absoluteFilePath() == keep
			|| info.lastModified().secsTo(now) < kCleanAge) {
			continue;
		}
		QDir(info.absoluteFilePath()).removeRecursively();
	}
}

[[nodiscard]] int Attempts(const QString &version) {
	return (Exd::String(u"exd_update_attempt"_q) == version)
		? Exd::Int(u"exd_update_attempts"_q)
		: 0;
}

void AddAttempt(const QString &version) {
	const auto count = Attempts(version) + 1;
	auto &config = Exd::Config::Instance();
	config.setString(u"exd_update_attempt"_q, version);
	config.setInt(u"exd_update_attempts"_q, count);
	config.saveNow();
}

[[nodiscard]] bool StartReplace(const QString &archive) {
	const auto folder = QFileInfo(archive).absolutePath();
	const auto stage = folder + u"/stage"_q;
	const auto target = TargetPath();
	const auto pid = QString::number(QCoreApplication::applicationPid());
	switch (CurrentKind()) {
	case Kind::Portable: {
		const auto exe = QCoreApplication::applicationFilePath();
		const auto own = QFileInfo(exe).fileName();
		const auto renamed = own.compare(
			u"Telegram.exe"_q,
			Qt::CaseInsensitive) != 0;
		const auto script = folder + u"/update.ps1"_q;
		const auto text = QStringList{
			u"Wait-Process -Id "_q + pid + u" -ErrorAction SilentlyContinue"_q,
			u"$stage = "_q + Quoted(QDir::toNativeSeparators(stage), false),
			u"Expand-Archive -LiteralPath "_q
				+ Quoted(QDir::toNativeSeparators(archive), false)
				+ u" -DestinationPath $stage -Force"_q,
			u"$src = $stage"_q,
			u"$inner = @(Get-ChildItem -LiteralPath $stage)"_q,
			u"if ($inner.Count -eq 1 -and $inner[0].PSIsContainer) "
				"{ $src = $inner[0].FullName }"_q,
			u"robocopy $src "_q
				+ Quoted(QDir::toNativeSeparators(target), false)
				+ (renamed ? u" /XF Telegram.exe"_q : QString())
				+ u" /E /R:20 /W:1 /NFL /NDL /NJH /NJS | Out-Null"_q,
			(renamed
				? (u"Copy-Item -LiteralPath "
					"(Join-Path $src 'Telegram.exe') -Destination "_q
					+ Quoted(QDir::toNativeSeparators(exe), false)
					+ u" -Force"_q)
				: QString()),
			u"Remove-Item -LiteralPath $stage -Recurse -Force "
				"-ErrorAction SilentlyContinue"_q,
			u"Remove-Item -LiteralPath "_q
				+ Quoted(QDir::toNativeSeparators(archive), false)
				+ u" -Force -ErrorAction SilentlyContinue"_q,
			u"Start-Process -FilePath "_q
				+ Quoted(QDir::toNativeSeparators(exe), false),
		}.join(u"\r\n"_q);
		return WriteScript(script, text)
			&& QProcess::startDetached(u"powershell"_q, {
				u"-NoProfile"_q,
				u"-ExecutionPolicy"_q,
				u"Bypass"_q,
				u"-WindowStyle"_q,
				u"Hidden"_q,
				u"-File"_q,
				QDir::toNativeSeparators(script),
			});
	}
	case Kind::Linux: {
		const auto wrapper = target + u"/exDesktop"_q;
		const auto launch = QFile::exists(wrapper)
			? wrapper
			: QCoreApplication::applicationFilePath();
		const auto script = folder + u"/update.sh"_q;
		const auto text = QStringList{
			u"while kill -0 "_q + pid + u" 2>/dev/null; do sleep 1; done"_q,
			u"STAGE="_q + Quoted(stage, true),
			u"mkdir -p \"$STAGE\" || exit 1"_q,
			u"tar -xzf "_q + Quoted(archive, true)
				+ u" -C \"$STAGE\" || exit 1"_q,
			u"SRC=\"$STAGE\""_q,
			u"set -- \"$STAGE\"/*"_q,
			u"if [ $# -eq 1 ] && [ -d \"$1\" ]; then SRC=\"$1\"; fi"_q,
			u"cp -Rf \"$SRC\"/. "_q + Quoted(target, true) + u"/ || exit 1"_q,
			u"nohup "_q + Quoted(launch, true)
				+ u" >/dev/null 2>&1 &"_q,
		}.join('\n') + '\n';
		return WriteScript(script, text)
			&& QProcess::startDetached(u"/bin/sh"_q, { script });
	}
	case Kind::Mac: {
		const auto old = target + u".old"_q;
		const auto script = folder + u"/update.sh"_q;
		const auto text = QStringList{
			u"while kill -0 "_q + pid + u" 2>/dev/null; do sleep 1; done"_q,
			u"STAGE="_q + Quoted(stage, true),
			u"TARGET="_q + Quoted(target, true),
			u"OLD="_q + Quoted(old, true),
			u"mkdir -p \"$STAGE\" || exit 1"_q,
			u"ditto -x -k "_q + Quoted(archive, true)
				+ u" \"$STAGE\" || exit 1"_q,
			u"APP=$(find \"$STAGE\" -maxdepth 1 -name '*.app' | head -n 1)"_q,
			u"[ -n \"$APP\" ] || exit 1"_q,
			u"rm -rf \"$OLD\""_q,
			u"mv \"$TARGET\" \"$OLD\" || exit 1"_q,
			u"if ditto \"$APP\" \"$TARGET\"; then rm -rf \"$OLD\"; "
				"else rm -rf \"$TARGET\"; mv \"$OLD\" \"$TARGET\"; fi"_q,
			u"xattr -dr com.apple.quarantine \"$TARGET\" 2>/dev/null"_q,
			u"open \"$TARGET\""_q,
		}.join('\n') + '\n';
		return WriteScript(script, text)
			&& QProcess::startDetached(u"/bin/sh"_q, { script });
	}
	case Kind::Setup:
	case Kind::None: break;
	}
	return false;
}

void RunInstaller(const QString &path) {
	Verify(path, [=](bool ok) {
		if (!ok) {
			QFile::remove(path);
			Instance().downloaded = QString();
			Instance().progress = -1.;
			return;
		}
		const auto started = (CurrentKind() == Kind::Setup)
			? QProcess::startDetached(path, {
				u"/SILENT"_q,
				u"/SUPPRESSMSGBOXES"_q,
				u"/NORESTART"_q,
				u"/CLOSEAPPLICATIONS"_q,
				u"/RESTARTAPPLICATIONS"_q,
			})
			: StartReplace(path);
		if (started) {
			AddAttempt(Instance().version);
			Core::Quit();
		}
	});
}

void Download(bool install) {
	auto &state = Instance();
	if (!Installable()) {
		return;
	}
	state.installAfterDownload = state.installAfterDownload || install;
	if (!state.downloaded.isEmpty() && QFile::exists(state.downloaded)) {
		if (state.installAfterDownload) {
			RunInstaller(state.downloaded);
		}
		return;
	} else if (state.downloading) {
		return;
	}
	CleanUpdates();
	const auto storage = QStorageInfo(QDir::tempPath());
	if (storage.isValid()
		&& storage.bytesAvailable() < kSpaceFactor * state.assetSize) {
		state.progress = -1.;
		return;
	}
	const auto folder = UpdatesFolder()
		+ '/'
		+ QUuid::createUuid().toString(QUuid::WithoutBraces);
	QDir().mkpath(folder);
	const auto path = folder + '/' + state.assetName;
	const auto file = std::make_shared<QFile>(path);
	if (!file->open(QIODevice::WriteOnly)) {
		state.progress = -1.;
		return;
	}
	state.downloading = true;
	state.progress = 0.;
	if (!state.manager) {
		state.manager = new QNetworkAccessManager(qApp);
	}
	auto request = QNetworkRequest(QUrl(state.assetUrl));
	request.setRawHeader("User-Agent", "exDesktop");
	request.setAttribute(
		QNetworkRequest::RedirectPolicyAttribute,
		QNetworkRequest::NoLessSafeRedirectPolicy);
	const auto reply = state.manager->get(request);
	QObject::connect(reply, &QNetworkReply::readyRead, [=] {
		file->write(reply->readAll());
	});
	QObject::connect(reply, &QNetworkReply::downloadProgress, [=](
			qint64 received,
			qint64 total) {
		if (total > 0) {
			Instance().progress = std::clamp(
				float64(received) / float64(total),
				0.,
				0.99);
		}
	});
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		reply->deleteLater();
		file->write(reply->readAll());
		file->close();
		auto &state = Instance();
		if (reply->error() != QNetworkReply::NoError) {
			state.downloading = false;
			state.progress = -1.;
			QFile::remove(path);
			return;
		}
		Verify(path, [=](bool ok) {
			auto &state = Instance();
			state.downloading = false;
			if (!ok) {
				state.progress = -1.;
				QFile::remove(path);
				return;
			}
			state.downloaded = path;
			state.progress = 1.;
			if (state.installAfterDownload) {
				RunInstaller(path);
			}
		});
	});
}

void Apply(const QJsonObject &object, Fn<void(CheckResult)> done) {
	const auto tag = object.value(u"tag_name"_q).toString();
	if (tag.isEmpty() || object.value(u"draft"_q).toBool()) {
		if (done) {
			done(CheckResult::Failed);
		}
		return;
	}
	auto &state = Instance();
	if (state.version != tag) {
		state.downloaded = QString();
		state.progress = -1.;
	}
	state.version = tag;
	state.notes = object.value(u"body"_q).toString();
	state.published = QDateTime::fromString(
		object.value(u"published_at"_q).toString(),
		Qt::ISODate).toLocalTime();
	state.prerelease = object.value(u"prerelease"_q).toBool();
	const auto page = object.value(u"html_url"_q).toString();
	state.url = page.startsWith(
		u"https://github.com/metawka/exDesktop/"_q)
		? page
		: QString();
	state.assetUrl = QString();
	state.assetName = QString();
	state.assetDigest = QString();
	state.assetSize = 0;
	for (const auto &asset : object.value(u"assets"_q).toArray()) {
		const auto info = asset.toObject();
		const auto name = info.value(u"name"_q).toString();
		const auto url = info.value(u"browser_download_url"_q).toString();
		const auto digest = info.value(u"digest"_q).toString();
		if (AssetMatches(name)
			&& !name.contains('/')
			&& !name.contains('\\')
			&& url.startsWith(
				u"https://github.com/metawka/exDesktop/releases/download/"_q)
			&& digest.startsWith(u"sha256:"_q)) {
			state.assetName = name;
			state.assetUrl = url;
			state.assetDigest = digest.mid(7).toLower();
			state.assetSize = info.value(u"size"_q).toInteger();
			break;
		}
	}
	state.newer = (Parse(tag) > Current());
	state.available = state.newer
		&& (Exd::String(u"exd_update_skip"_q) != tag);
	if (state.available.current()) {
		const auto mode = Exd::Int(u"auto_update"_q);
		if ((mode == 0 || mode == 1) && Attempts(tag) < kMaxAttempts) {
			Download(mode == 0);
		}
	}
	if (done) {
		done(state.newer ? CheckResult::Available : CheckResult::Latest);
	}
}

void CheckApi(Fn<void(CheckResult)> done) {
	auto &state = Instance();
	if (!state.manager) {
		state.manager = new QNetworkAccessManager(qApp);
	}
	const auto beta = Exd::Bool(u"exd_update_beta"_q);
	auto request = QNetworkRequest(QUrl(beta
		? u"https://api.github.com/repos/metawka/exDesktop/releases?per_page=10"_q
		: u"https://api.github.com/repos/metawka/exDesktop/releases/latest"_q));
	request.setRawHeader("Accept", "application/vnd.github+json");
	request.setRawHeader("User-Agent", "exDesktop");
	const auto reply = state.manager->get(request);
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			if (done) {
				done(CheckResult::Failed);
			}
			return;
		}
		const auto document = QJsonDocument::fromJson(reply->readAll());
		if (!beta) {
			Apply(document.object(), done);
			return;
		}
		for (const auto &item : document.array()) {
			const auto object = item.toObject();
			if (!object.value(u"draft"_q).toBool()) {
				Apply(object, done);
				return;
			}
		}
		if (done) {
			done(CheckResult::Failed);
		}
	});
}

void Check(Fn<void(CheckResult)> done = nullptr) {
	auto &state = Instance();
	if (!state.manager) {
		state.manager = new QNetworkAccessManager(qApp);
	}
	const auto beta = Exd::Bool(u"exd_update_beta"_q);
	auto request = QNetworkRequest(QUrl(
		u"https://raw.githubusercontent.com/metawka/exDesktop/main/"_q
		+ (beta ? u"latest-beta.json"_q : u"latest.json"_q)));
	request.setRawHeader("User-Agent", "exDesktop");
	request.setAttribute(
		QNetworkRequest::CacheLoadControlAttribute,
		QNetworkRequest::AlwaysNetwork);
	request.setTransferTimeout(10000);
	const auto reply = state.manager->get(request);
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		reply->deleteLater();
		const auto object = (reply->error() == QNetworkReply::NoError)
			? QJsonDocument::fromJson(reply->readAll()).object()
			: QJsonObject();
		if (object.value(u"tag_name"_q).toString().isEmpty()) {
			CheckApi(done);
			return;
		}
		Apply(object, done);
	});
}

} // namespace

void Start() {
	auto &state = Instance();
	if (state.timer) {
		return;
	}
	crl::async([] { CleanUpdates(); });
	state.timer = std::make_unique<base::Timer>([] {
		Check();
		Instance().timer->callOnce(kCheckInterval);
	});
	state.timer->callOnce(kFirstCheckDelay);
}

void CheckNow(Fn<void(CheckResult)> done) {
	Check(std::move(done));
}

int Build() {
	return kExdBuild;
}

int BaseVersion() {
	return kExdBaseNumber;
}

QString VersionText() {
	return QString::fromLatin1(kExdBase)
		+ '.'
		+ QString::number(kExdBuild)
		+ QString::fromLatin1(kExdSuffix);
}

rpl::producer<bool> AvailableValue() {
	return Instance().available.value();
}

QString AvailableVersion() {
	return Instance().version;
}

void Install() {
	auto &state = Instance();
	if (Installable()) {
		Download(true);
	} else {
		OpenRelease();
	}
}

Release LatestRelease() {
	const auto &state = Instance();
	return {
		.version = state.version,
		.notes = state.notes,
		.published = state.published,
		.prerelease = state.prerelease,
		.newer = state.newer,
		.installable = Installable(),
		.size = state.assetSize,
	};
}

rpl::producer<float64> ProgressValue() {
	return Instance().progress.value();
}

void Skip() {
	auto &state = Instance();
	Exd::Config::Instance().setString(u"exd_update_skip"_q, state.version);
	state.available = false;
}

void OpenAllReleases() {
	UrlClickHandler::Open(u"https://github.com/metawka/exDesktop/releases"_q);
}

void OpenRelease() {
	const auto &url = Instance().url;
	UrlClickHandler::Open(url.isEmpty()
		? u"https://github.com/metawka/exDesktop/releases/latest"_q
		: url);
}

} // namespace Exd::Update
