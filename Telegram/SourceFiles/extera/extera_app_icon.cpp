#include "extera/extera_app_icon.h"

#include "extera/extera_config.h"
#include "settings.h"
#include "lang/lang_keys.h"
#include "core/application.h"
#include "main/main_domain.h"
#include "tray.h"
#include "ui/painter.h"
#include "window/main_window.h"

#include <QtCore/QBuffer>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>

#ifdef Q_OS_WIN
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace Extera::AppIcon {
namespace {

[[nodiscard]] QColor Lighter(QColor color, float64 amount) {
	return QColor(
		color.red() + int((255 - color.red()) * amount),
		color.green() + int((255 - color.green()) * amount),
		color.blue() + int((255 - color.blue()) * amount));
}

[[nodiscard]] QColor AccentColor() {
#ifdef Q_OS_WIN
	const auto settings = QSettings(
		u"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM"_q,
		QSettings::NativeFormat);
	const auto value = settings.value(u"AccentColor"_q);
	if (value.isValid()) {
		const auto abgr = value.toUInt();
		return QColor(abgr & 0xFF, (abgr >> 8) & 0xFF, (abgr >> 16) & 0xFF);
	}
#endif
	return QColor(34, 135, 203);
}

[[nodiscard]] const QImage &Glyph() {
	static const auto result = QImage(u":/gui/art/app_icon_glyph.png"_q)
		.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	return result;
}

[[nodiscard]] QString IconFolder() {
	return cWorkingDir() + u"tdata/app_icons"_q;
}

[[nodiscard]] QString IconPath(const QString &id, bool square) {
	return IconFolder()
		+ u"/exDesktop_"_q
		+ (id.isEmpty() ? u"default"_q : id)
		+ (square ? u"_square"_q : u"_round"_q)
		+ u".ico"_q;
}

void RemoveOldIcons(const QString &keep) {
	const auto dir = QDir(IconFolder());
	for (const auto &info : dir.entryInfoList(
			{ u"exDesktop.ico"_q, u"exDesktop_*.ico"_q },
			QDir::Files)) {
		if (info.absoluteFilePath() != QFileInfo(keep).absoluteFilePath()) {
			QFile::remove(info.absoluteFilePath());
		}
	}
}

[[nodiscard]] QByteArray IconFile(const QString &id, bool square) {
	const auto sizes = std::vector<int>{ 16, 24, 32, 48, 64, 128, 256 };
	auto images = std::vector<QByteArray>();
	for (const auto size : sizes) {
		auto bytes = QByteArray();
		auto buffer = QBuffer(&bytes);
		buffer.open(QIODevice::WriteOnly);
		Render(size, id, square).save(&buffer, "PNG");
		images.push_back(bytes);
	}
	auto result = QByteArray();
	const auto push16 = [&](int value) {
		result.append(char(value & 0xFF));
		result.append(char((value >> 8) & 0xFF));
	};
	const auto push32 = [&](int value) {
		push16(value & 0xFFFF);
		push16((value >> 16) & 0xFFFF);
	};
	push16(0);
	push16(1);
	push16(int(sizes.size()));
	auto offset = 6 + 16 * int(sizes.size());
	for (auto i = 0; i != int(sizes.size()); ++i) {
		const auto size = sizes[i];
		result.append(char(size >= 256 ? 0 : size));
		result.append(char(size >= 256 ? 0 : size));
		result.append(char(0));
		result.append(char(0));
		push16(1);
		push16(32);
		push32(int(images[i].size()));
		push32(offset);
		offset += int(images[i].size());
	}
	for (const auto &image : images) {
		result.append(image);
	}
	return result;
}

#ifdef Q_OS_WIN
void SetShortcutIcon(const QString &link, const QString &icon) {
	if (!QFile::exists(link)) {
		return;
	}
	auto shellLink = (IShellLinkW*)nullptr;
	if (FAILED(CoCreateInstance(
			CLSID_ShellLink,
			nullptr,
			CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&shellLink)))) {
		return;
	}
	auto file = (IPersistFile*)nullptr;
	if (SUCCEEDED(shellLink->QueryInterface(IID_PPV_ARGS(&file)))) {
		const auto path = QDir::toNativeSeparators(link).toStdWString();
		if (SUCCEEDED(file->Load(path.c_str(), STGM_READWRITE))) {
			const auto location = QDir::toNativeSeparators(icon)
				.toStdWString();
			shellLink->SetIconLocation(location.c_str(), 0);
			file->Save(path.c_str(), TRUE);
			SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, path.c_str(), nullptr);
		}
		file->Release();
	}
	shellLink->Release();
}
[[nodiscard]] QString LinkTarget(const QString &link) {
	auto result = QString();
	auto shellLink = (IShellLinkW*)nullptr;
	if (FAILED(CoCreateInstance(
			CLSID_ShellLink,
			nullptr,
			CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&shellLink)))) {
		return result;
	}
	auto file = (IPersistFile*)nullptr;
	if (SUCCEEDED(shellLink->QueryInterface(IID_PPV_ARGS(&file)))) {
		const auto path = QDir::toNativeSeparators(link).toStdWString();
		if (SUCCEEDED(file->Load(path.c_str(), STGM_READ))) {
			WCHAR target[MAX_PATH] = { 0 };
			if (SUCCEEDED(shellLink->GetPath(target, MAX_PATH, nullptr, 0))) {
				result = QDir::fromNativeSeparators(
					QString::fromWCharArray(target)).toLower();
			}
		}
		file->Release();
	}
	shellLink->Release();
	return result;
}

[[nodiscard]] bool OwnTarget(const QString &target) {
	if (target.isEmpty()) {
		return false;
	}
	const auto exe = QDir::fromNativeSeparators(
		QCoreApplication::applicationFilePath()).toLower();
	if (target == exe) {
		return true;
	}
	const auto dir = QFileInfo(exe).absolutePath() + '/';
	return target.startsWith(dir)
		&& QFileInfo(target).fileName().startsWith(u"unins"_q)
		&& target.endsWith(u".exe"_q);
}

void UpdateLinksIn(const QString &folder, const QString &icon, int depth) {
	const auto dir = QDir(folder);
	if (!dir.exists()) {
		return;
	}
	for (const auto &info : dir.entryInfoList({ u"*.lnk"_q }, QDir::Files)) {
		if (OwnTarget(LinkTarget(info.absoluteFilePath()))) {
			SetShortcutIcon(info.absoluteFilePath(), icon);
		}
	}
	if (depth > 0) {
		for (const auto &info : dir.entryInfoList(
				QDir::Dirs | QDir::NoDotAndDotDot)) {
			UpdateLinksIn(info.absoluteFilePath(), icon, depth - 1);
		}
	}
}

void UpdateUninstallIcon(const QString &icon) {
	const auto key = std::wstring(
		L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
		L"{7D324782-E0D8-4A3C-BCF8-ECABD916542F}_is1");
	auto handle = HKEY();
	if (RegOpenKeyExW(
			HKEY_CURRENT_USER,
			key.c_str(),
			0,
			KEY_SET_VALUE | KEY_QUERY_VALUE,
			&handle) != ERROR_SUCCESS) {
		return;
	}
	auto location = std::array<wchar_t, MAX_PATH * 2>();
	auto locationSize = DWORD(location.size() * sizeof(wchar_t));
	auto type = DWORD();
	const auto read = RegQueryValueExW(
		handle,
		L"InstallLocation",
		nullptr,
		&type,
		reinterpret_cast<BYTE*>(location.data()),
		&locationSize);
	const auto installed = (read == ERROR_SUCCESS)
		? QDir::cleanPath(QDir::fromNativeSeparators(
			QString::fromWCharArray(location.data())))
		: QString();
	const auto own = QDir::cleanPath(QCoreApplication::applicationDirPath());
	if (installed.isEmpty()
		|| installed.compare(own, Qt::CaseInsensitive) != 0) {
		RegCloseKey(handle);
		return;
	}
	const auto value = QDir::toNativeSeparators(icon).toStdWString();
	RegSetValueExW(
		handle,
		L"DisplayIcon",
		0,
		REG_SZ,
		reinterpret_cast<const BYTE*>(value.c_str()),
		DWORD((value.size() + 1) * sizeof(wchar_t)));
	RegCloseKey(handle);
}
#endif

} // namespace

std::vector<Variant> Variants() {
	const auto accent = AccentColor();
	return {
		{ QString(), QColor(233, 89, 51), QColor(251, 123, 119), Qt::white },
		{
			u"telegram"_q,
			QColor(34, 135, 203),
			QColor(85, 190, 240),
			Qt::white,
		},
		{ u"accent"_q, accent, Lighter(accent, 0.35), Qt::white },
		{
			u"dark"_q,
			QColor(28, 28, 32),
			QColor(58, 58, 66),
			QColor(251, 124, 116),
		},
		{
			u"light"_q,
			QColor(240, 240, 244),
			QColor(255, 255, 255),
			QColor(233, 89, 51),
		},
		{ u"material"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/material.png"_q },
		{ u"material_dark"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/material_dark.png"_q },
		{ u"google"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/google.png"_q },
		{ u"google_dark"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/google_dark.png"_q },
		{ u"nothing"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/nothing.png"_q },
		{ u"nothing_light"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/nothing_light.png"_q },
		{ u"newyear"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/newyear.png"_q },
		{ u"newyear_night"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/newyear_night.png"_q },
		{ u"pixel"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/pixel.png"_q },
		{ u"pixel_light"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/pixel_light.png"_q },
		{ u"engraved"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/engraved.png"_q },
		{ u"glitch"_q, QColor(), QColor(), QColor(), u":/gui/art/exd_icons/glitch.png"_q },
	};
}

QString Title(const QString &id) {
	if (id.isEmpty()) {
		return tr::lng_extera_app_icon_default(tr::now);
	} else if (id == u"telegram"_q) {
		return tr::lng_exd_app_icon_telegram(tr::now);
	} else if (id == u"accent"_q) {
		return tr::lng_exd_app_icon_accent(tr::now);
	} else if (id == u"dark"_q) {
		return tr::lng_exd_app_icon_dark(tr::now);
	} else if (id == u"light"_q) {
		return tr::lng_exd_app_icon_light(tr::now);
	} else if (id == u"material"_q) {
		return tr::lng_exd_app_icon_material(tr::now);
	} else if (id == u"material_dark"_q) {
		return tr::lng_exd_app_icon_material_dark(tr::now);
	} else if (id == u"google"_q) {
		return tr::lng_exd_app_icon_google(tr::now);
	} else if (id == u"google_dark"_q) {
		return tr::lng_exd_app_icon_google_dark(tr::now);
	} else if (id == u"nothing"_q) {
		return tr::lng_exd_app_icon_nothing(tr::now);
	} else if (id == u"nothing_light"_q) {
		return tr::lng_exd_app_icon_nothing_light(tr::now);
	} else if (id == u"newyear"_q) {
		return tr::lng_exd_app_icon_newyear(tr::now);
	} else if (id == u"newyear_night"_q) {
		return tr::lng_exd_app_icon_newyear_night(tr::now);
	} else if (id == u"pixel"_q) {
		return tr::lng_exd_app_icon_pixel(tr::now);
	} else if (id == u"pixel_light"_q) {
		return tr::lng_exd_app_icon_pixel_light(tr::now);
	} else if (id == u"engraved"_q) {
		return tr::lng_exd_app_icon_engraved(tr::now);
	} else if (id == u"glitch"_q) {
		return tr::lng_exd_app_icon_glitch(tr::now);
	}
	return id;
}

QImage Render(int size, const QString &id, bool square) {
	const auto variants = Variants();
	const auto i = ranges::find(variants, id, &Variant::id);
	const auto &variant = (i != end(variants)) ? *i : variants.front();

	auto result = QImage(
		QSize(size, size),
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);

	if (!variant.image.isEmpty()) {
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		const auto rect = QRectF(0, 0, size, size);
		auto path = QPainterPath();
		if (square) {
			path.addRoundedRect(rect, size * 0.23, size * 0.23);
		} else {
			path.addEllipse(rect);
		}
		p.setClipPath(path);
		p.drawImage(rect, QImage(variant.image).scaled(
			size,
			size,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation));
		return result;
	}

	auto glyph = Glyph().scaled(
		size,
		size,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	{
		auto p = QPainter(&glyph);
		p.setCompositionMode(QPainter::CompositionMode_SourceIn);
		p.fillRect(glyph.rect(), variant.fg);
	}

	auto p = QPainter(&result);
	auto hq = PainterHighQualityEnabler(p);
	auto gradient = QLinearGradient(0, size, size, 0);
	gradient.setColorAt(0., variant.from);
	gradient.setColorAt(1., variant.to);
	p.setPen(Qt::NoPen);
	p.setBrush(gradient);
	const auto rect = QRectF(0, 0, size, size);
	if (square) {
		const auto radius = size * 0.23;
		p.drawRoundedRect(rect, radius, radius);
	} else {
		p.drawEllipse(rect);
	}
	p.drawImage(0, 0, glyph);
	return result;
}

QImage Current(int size) {
	return Render(
		size,
		Extera::String(u"app_icon"_q),
		Extera::Bool(u"app_icon_square"_q));
}

void ApplyToShortcuts() {
#ifdef Q_OS_WIN
	const auto id = Extera::String(u"app_icon"_q);
	const auto square = Extera::Bool(u"app_icon_square"_q);
	auto icon = QCoreApplication::applicationFilePath();
	if (!id.isEmpty() || square) {
		const auto path = IconPath(id, square);
		QDir().mkpath(QFileInfo(path).absolutePath());
		auto file = QFile(path);
		if (file.open(QIODevice::WriteOnly)) {
			file.write(IconFile(id, square));
			file.close();
			icon = path;
		}
	}
	for (const auto location : {
			QStandardPaths::ApplicationsLocation,
			QStandardPaths::DesktopLocation }) {
		for (const auto &folder : QStandardPaths::standardLocations(
				location)) {
			UpdateLinksIn(folder, icon, 1);
		}
	}
	const auto appData = QDir::fromNativeSeparators(
		qEnvironmentVariable("APPDATA"));
	UpdateLinksIn(
		appData + u"/Microsoft/Internet Explorer/Quick Launch"_q,
		icon,
		2);
	UpdateLinksIn(
		QDir::fromNativeSeparators(qEnvironmentVariable("PROGRAMDATA"))
			+ u"/Microsoft/Windows/Start Menu/Programs"_q,
		icon,
		1);
	UpdateUninstallIcon(icon);
	RemoveOldIcons(icon);
	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
#endif
}

void Apply() {
	ApplyToShortcuts();
	Window::RefreshLogo();
	Window::OverrideApplicationIcon(Window::Logo());
	Core::App().refreshApplicationIcon();
	Core::App().tray().updateIconCounters();
	Core::App().domain().notifyUnreadBadgeChanged();
}

void MakeDefaultClient() {
#ifdef Q_OS_WIN
	for (const auto protocol : { L"tg", L"tonsite", L"ton" }) {
		const auto path = std::wstring(
			L"Software\\Microsoft\\Windows\\Shell\\Associations\\"
			L"UrlAssociations\\") + protocol + L"\\UserChoice";
		RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
		RegDeleteKeyW(HKEY_CURRENT_USER, path.c_str());
	}
#endif
	Core::Application::RegisterUrlScheme();
#ifdef Q_OS_WIN
	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
#endif
}

} // namespace Extera::AppIcon
