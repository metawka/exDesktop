#include "exd/exd_icon_packs.h"

#include "base/zlib_help.h"
#include "exd/exd_config.h"
#include "lang/lang_keys.h"
#include "settings.h"
#include "ui/style/style_core.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtWidgets/QApplication>

namespace Exd::IconPacks {
namespace {

constexpr auto kMaxArchive = 32 * 1024 * 1024;
constexpr auto kMaxTotal = 64 * 1024 * 1024;
constexpr auto kMaxIcon = 1024 * 1024;
constexpr auto kMaxMetadata = 1024 * 1024;
constexpr auto kMaxEntries = 3000;
constexpr auto kMaxText = 64;

const auto kMetadata = u"metadata.json"_q;

[[nodiscard]] const QStringList &ResourceIds() {
	static const auto result = QStringList{
		u"phosphor"_q,
		u"phosphor_duotone"_q,
		u"phosphor_fill"_q,
		u"tabler"_q,
		u"lucide"_q,
	};
	return result;
}

[[nodiscard]] int EmbeddedBase(const QString &id) {
	return (id == u"telegram"_q)
		? 0
		: (id == u"solar"_q)
		? 1
		: (id == u"remix"_q)
		? 2
		: -1;
}

using Names = base::flat_map<QString, QStringList>;

rpl::event_stream<> ChangesStream;

[[nodiscard]] QByteArray Resource(const QString &name) {
	auto file = QFile(u":/exd/icon_packs/"_q + name + u".json"_q);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

[[nodiscard]] QString Folder() {
	return cWorkingDir() + u"tdata/exd_icons/"_q;
}

[[nodiscard]] const Names &AndroidNames() {
	static const auto result = [] {
		auto list = Names();
		const auto object = QJsonDocument::fromJson(
			Resource(u"android"_q)).object();
		for (auto i = object.begin(); i != object.end(); ++i) {
			auto names = QStringList();
			for (const auto &name : i.value().toArray()) {
				names.push_back(name.toString());
			}
			list.emplace(i.key(), std::move(names));
		}
		return list;
	}();
	return result;
}

[[nodiscard]] Pack ParseBuiltIn(const QString &id) {
	const auto object = QJsonDocument::fromJson(Resource(id)).object();
	auto result = Pack{
		.id = id,
		.name = object.value(u"name"_q).toString(),
		.author = object.value(u"author"_q).toString(),
		.version = object.value(u"license"_q).toString(),
		.base = 1,
		.builtin = true,
	};
	auto files = std::vector<QByteArray>();
	for (const auto &svg : object.value(u"svgs"_q).toArray()) {
		files.push_back(svg.toString().toUtf8());
	}
	const auto icons = object.value(u"icons"_q).toObject();
	for (auto i = icons.begin(); i != icons.end(); ++i) {
		const auto index = i.value().toInt(-1);
		if (index >= 0 && index < int(files.size())) {
			result.files.emplace(i.key(), files[index]);
		}
	}
	return result;
}

[[nodiscard]] bool SafeId(const QString &id) {
	return !id.isEmpty()
		&& id.size() <= kMaxText
		&& !id.startsWith('.')
		&& ranges::all_of(id, [](QChar ch) {
			return (ch.unicode() < 128)
				&& (ch.isLetterOrNumber()
					|| ch == '_'
					|| ch == '-'
					|| ch == '.');
		});
}

[[nodiscard]] QString Short(const QJsonValue &value) {
	return value.toString().simplified().left(kMaxText);
}

[[nodiscard]] bool IsBuiltIn(const QString &id) {
	return (EmbeddedBase(id) >= 0) || ResourceIds().contains(id);
}

// Metadata
[[nodiscard]] ReadResult Parse(
		const QByteArray &metadata,
		Fn<QByteArray(const QString &)> file,
		bool check) {
	const auto document = QJsonDocument::fromJson(metadata);
	if (!document.isObject()) {
		return { .error = tr::lng_exd_icons_error_metadata(tr::now) };
	}
	const auto object = document.object();
	auto pack = Pack{
		.id = object.value(u"packId"_q).toString(),
		.name = Short(object.value(u"packName"_q)),
		.author = Short(object.value(u"author"_q)),
		.version = Short(object.value(u"version"_q)),
	};
	if (pack.name.isEmpty()) {
		return { .error = tr::lng_exd_icons_error_metadata(tr::now) };
	}
	if (!SafeId(pack.id) || IsBuiltIn(pack.id)) {
		pack.id = NewId(pack.id + pack.name);
	}
	auto result = ReadResult();
	auto cache = base::flat_map<QString, QByteArray>();
	const auto load = [&](const QString &name) {
		const auto i = cache.find(name);
		if (i != end(cache)) {
			return i->second;
		}
		auto bytes = file(name);
		if (!bytes.isEmpty() && check && !style::ValidIconFile(bytes)) {
			bytes = QByteArray();
		}
		if (bytes.isEmpty()) {
			++result.skipped;
		}
		return cache.emplace(name, std::move(bytes)).first->second;
	};
	const auto desktop = object.value(u"desktop"_q).toObject();
	const auto icons = object.value(u"icons"_q).toObject();
	for (const auto &[key, names] : AndroidNames()) {
		auto bytes = QByteArray();
		if (const auto own = desktop.value(key).toString(); !own.isEmpty()) {
			bytes = load(own);
		}
		for (const auto &name : names) {
			if (!bytes.isEmpty()) {
				break;
			}
			const auto mapped = icons.value(name).toString();
			if (!mapped.isEmpty()) {
				bytes = load(mapped);
			}
		}
		if (!bytes.isEmpty()) {
			pack.files.emplace(key, bytes);
		}
	}
	if (pack.files.empty() && check) {
		result.error = tr::lng_exd_icons_error_empty(tr::now);
		return result;
	}
	result.pack = std::move(pack);
	return result;
}

struct Written {
	QByteArray metadata;
	std::vector<std::pair<QString, QByteArray>> files;
};

[[nodiscard]] Written Write(const Pack &pack) {
	auto result = Written();
	auto known = base::flat_map<QByteArray, QString>();
	auto icons = QJsonObject();
	auto desktop = QJsonObject();
	for (const auto &[key, bytes] : pack.files) {
		const auto hash = QCryptographicHash::hash(
			bytes,
			QCryptographicHash::Sha1).toHex();
		auto i = known.find(hash);
		if (i == end(known)) {
			const auto name = QString::fromLatin1(hash.left(16))
				+ (bytes.left(512).trimmed().startsWith('<')
					? u".svg"_q
					: u".png"_q);
			i = known.emplace(hash, name).first;
			result.files.push_back({ name, bytes });
		}
		desktop.insert(key, i->second);
		const auto names = AndroidNames().find(key);
		if (names != end(AndroidNames())
			&& !names->second.isEmpty()
			&& !icons.contains(names->second.front())) {
			icons.insert(names->second.front(), i->second);
		}
	}
	result.metadata = QJsonDocument(QJsonObject{
		{ u"packId"_q, pack.id },
		{ u"packName"_q, pack.name },
		{ u"author"_q, pack.author },
		{ u"version"_q, pack.version },
		{ u"icons"_q, icons },
		{ u"desktop"_q, desktop },
	}).toJson(QJsonDocument::Compact);
	return result;
}

[[nodiscard]] bool WriteFile(const QString &path, const QByteArray &data) {
	auto file = QSaveFile(path);
	return file.open(QIODevice::WriteOnly)
		&& (file.write(data) == data.size())
		&& file.commit();
}

[[nodiscard]] std::optional<Pack> Load(const QString &id) {
	if (!SafeId(id)) {
		return std::nullopt;
	}
	const auto folder = Folder() + id + '/';
	auto metadata = QFile(folder + kMetadata);
	if (!metadata.open(QIODevice::ReadOnly)
		|| metadata.size() > kMaxMetadata) {
		return std::nullopt;
	}
	auto result = Parse(metadata.readAll(), [&](const QString &name) {
		if (name.contains('/') || name.contains('\\')) {
			return QByteArray();
		}
		auto file = QFile(folder + name);
		return (file.open(QIODevice::ReadOnly) && file.size() <= kMaxIcon)
			? file.readAll()
			: QByteArray();
	}, false).pack;
	if (result) {
		result->id = id;
	}
	return result;
}

} // namespace

// Active
void Apply() {
	auto files = style::IconFiles();
	const auto id = BaseId();
	const auto embedded = EmbeddedBase(id);
	const auto base = (embedded >= 0) ? embedded : 1;
	if (embedded < 0) {
		files = ParseBuiltIn(id).files;
	}
	for (const auto &layer : Layers()) {
		if (const auto pack = Load(layer)) {
			for (const auto &[key, bytes] : pack->files) {
				files[key] = bytes;
			}
		}
	}
	style::ApplyIconPack(base, std::move(files));
}

void ApplyLive() {
	Apply();
	style::NotifyPaletteChanged();
	for (const auto widget : QApplication::allWidgets()) {
		widget->update();
	}
	ChangesStream.fire({});
}

QString BaseId() {
	const auto saved = String(u"icon_base"_q);
	if (IsBuiltIn(saved)) {
		return saved;
	}
	switch (Int(u"icon_pack"_q)) {
	case 0: return u"telegram"_q;
	case 1: return u"solar"_q;
	case 2: return u"remix"_q;
	}
	return Bool(u"md3_icons"_q) ? u"solar"_q : u"telegram"_q;
}

void SetBase(const QString &id) {
	if (BaseId() == id) {
		return;
	}
	Config::Instance().setString(u"icon_base"_q, id);
	ApplyLive();
}

QStringList Layers() {
	return String(u"icon_layers"_q).split(',', Qt::SkipEmptyParts);
}

void SetLayer(const QString &id, bool enabled) {
	auto list = Layers();
	list.removeAll(id);
	if (enabled) {
		list.push_back(id);
	}
	Config::Instance().setString(u"icon_layers"_q, list.join(','));
	ApplyLive();
}

rpl::producer<> Changes() {
	return ChangesStream.events();
}

// Packs
const std::vector<Pack> &BuiltIn() {
	static const auto result = [] {
		auto list = std::vector<Pack>{
			{
				.id = u"solar"_q,
				.name = u"Solar"_q,
				.author = u"480 Design"_q,
				.base = 1,
				.builtin = true,
			},
			{
				.id = u"remix"_q,
				.name = u"Remix"_q,
				.author = u"Remix Design"_q,
				.base = 2,
				.builtin = true,
			},
			{
				.id = u"telegram"_q,
				.name = u"Telegram"_q,
				.author = u"Telegram"_q,
				.base = 0,
				.builtin = true,
			},
		};
		for (const auto &id : ResourceIds()) {
			list.push_back(ParseBuiltIn(id));
		}
		return list;
	}();
	return result;
}

std::vector<Pack> Installed() {
	auto result = std::vector<Pack>();
	const auto list = QDir(Folder()).entryList(
		QDir::Dirs | QDir::NoDotAndDotDot,
		QDir::Name);
	for (const auto &id : list) {
		if (auto pack = Load(id)) {
			result.push_back(std::move(*pack));
		}
	}
	return result;
}

std::optional<Pack> Find(const QString &id) {
	const auto i = ranges::find(BuiltIn(), id, &Pack::id);
	return (i != end(BuiltIn())) ? std::make_optional(*i) : Load(id);
}

QString NewId(const QString &name) {
	return u"pack_"_q + QString::fromLatin1(QCryptographicHash::hash(
		name.toUtf8(),
		QCryptographicHash::Sha1).toHex().left(12));
}

bool Save(const Pack &pack) {
	if (!SafeId(pack.id) || IsBuiltIn(pack.id)) {
		return false;
	}
	const auto folder = Folder() + pack.id + '/';
	if (!QDir().mkpath(folder)) {
		return false;
	}
	const auto written = Write(pack);
	auto keep = QStringList{ kMetadata };
	for (const auto &[name, bytes] : written.files) {
		keep.push_back(name);
		if (!QFile::exists(folder + name)
			&& !WriteFile(folder + name, bytes)) {
			return false;
		}
	}
	if (!WriteFile(folder + kMetadata, written.metadata)) {
		return false;
	}
	for (const auto &name : QDir(folder).entryList(QDir::Files)) {
		if (!keep.contains(name)) {
			QFile::remove(folder + name);
		}
	}
	return true;
}

void Remove(const QString &id) {
	if (!SafeId(id) || IsBuiltIn(id)) {
		return;
	}
	QDir(Folder() + id).removeRecursively();
	SetLayer(id, false);
}

// Files
bool IsPackFile(const QString &path) {
	return path.endsWith(u".icons"_q, Qt::CaseInsensitive);
}

ReadResult Read(const QByteArray &data) {
	if (data.isEmpty() || data.size() > kMaxArchive) {
		return { .error = tr::lng_exd_icons_error_archive(tr::now) };
	}
	auto zip = zlib::FileToRead(data);
	auto info = unz_global_info();
	if (zip.getGlobalInfo(&info) != UNZ_OK
		|| !info.number_entry
		|| info.number_entry > kMaxEntries) {
		return { .error = tr::lng_exd_icons_error_archive(tr::now) };
	}
	auto total = int64();
	auto known = base::flat_map<QString, QByteArray>();
	auto prefix = QString();
	auto found = false;
	for (auto code = zip.goToFirstFile()
		; code == UNZ_OK
		; code = zip.goToNextFile()) {
		char name[512] = { 0 };
		auto details = unz_file_info();
		if (zip.getCurrentFileInfo(
				&details,
				name,
				sizeof(name) - 1,
				nullptr,
				0,
				nullptr,
				0) != UNZ_OK) {
			return { .error = tr::lng_exd_icons_error_archive(tr::now) };
		}
		auto path = QString::fromUtf8(name).replace('\\', '/');
		if (path.endsWith('/')
			|| path.startsWith(u"__MACOSX"_q)
			|| details.uncompressed_size > kMaxIcon) {
			continue;
		}
		total += int64(details.uncompressed_size);
		if (total > kMaxTotal) {
			return { .error = tr::lng_exd_icons_error_archive(tr::now) };
		}
		if (path.section('/', -1) == kMetadata
			&& (!found || path.size() < prefix.size() + kMetadata.size())) {
			prefix = path.chopped(kMetadata.size());
			found = true;
		}
		known.emplace(path, zip.readCurrentFileContent(kMaxIcon));
	}
	if (!found) {
		return { .error = tr::lng_exd_icons_error_metadata(tr::now) };
	}
	return Parse(known[prefix + kMetadata], [&](const QString &name) {
		for (const auto &path : {
				prefix + name,
				prefix + u"icons/"_q + name,
				prefix + name + u".svg"_q,
				prefix + name + u".png"_q }) {
			if (const auto i = known.find(path); i != end(known)) {
				return i->second;
			}
		}
		return QByteArray();
	}, true);
}

ReadResult ReadFile(const QString &path) {
	auto file = QFile(path);
	return (file.size() <= kMaxArchive && file.open(QIODevice::ReadOnly))
		? Read(file.readAll())
		: ReadResult{ .error = tr::lng_exd_icons_error_archive(tr::now) };
}

QByteArray Export(const Pack &pack) {
	auto written = Write(pack);
	written.files.insert(
		begin(written.files),
		{ kMetadata, written.metadata });
	auto zip = zlib::FileToWrite();
	auto info = zip_fileinfo();
	for (const auto &[name, bytes] : written.files) {
		const auto utf = name.toUtf8();
		zip.openNewFile(
			utf.constData(),
			&info,
			nullptr,
			0,
			nullptr,
			0,
			nullptr,
			Z_DEFLATED,
			Z_DEFAULT_COMPRESSION);
		zip.writeInFile(bytes.constData(), bytes.size());
		zip.closeFile();
	}
	zip.close();
	return (zip.error() == ZIP_OK) ? zip.result() : QByteArray();
}

QString ExportFile(const Pack &pack) {
	auto name = pack.name;
	for (auto &ch : name) {
		if (!ch.isLetterOrNumber() && ch != '-' && ch != '_' && ch != ' ') {
			ch = '_';
		}
	}
	const auto folder = cWorkingDir() + u"tdata/exd_icons_export/"_q;
	const auto path = folder + name.trimmed() + u".icons"_q;
	const auto data = Export(pack);
	return (!data.isEmpty()
		&& QDir().mkpath(folder)
		&& WriteFile(path, data))
		? path
		: QString();
}

// Icons
const std::vector<Glyph> &Glyphs() {
	static const auto result = [] {
		auto list = std::vector<Glyph>();
		auto index = base::flat_map<QString, int>();
		const auto used = style::IconPackKeys();
		for (const auto &[key, names] : AndroidNames()) {
			if (!ranges::contains(used, key)) {
				continue;
			}
			const auto id = names.isEmpty() ? key : names.front();
			const auto i = index.find(id);
			if (i != end(index)) {
				list[i->second].keys.push_back(key);
			} else {
				index.emplace(id, int(list.size()));
				auto name = key.section('/', -1);
				name.replace('_', ' ');
				list.push_back({ .name = name, .keys = { key } });
			}
		}
		ranges::sort(list, ranges::less(), &Glyph::name);
		return list;
	}();
	return result;
}

} // namespace Exd::IconPacks
