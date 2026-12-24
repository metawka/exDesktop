#include "exd/exd_ai_topics.h"

#include "base/random.h"
#include "base/unixtime.h"
#include "exd/exd_secure.h"
#include "lang/lang_keys.h"
#include "settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>

namespace Exd {
namespace {

constexpr auto kTitleLimit = 48;
constexpr auto kPreviewLimit = 160;

struct Store {
	std::vector<AiTopic> list;
	rpl::event_stream<> updates;
	bool loaded = false;
};

[[nodiscard]] Store &Data() {
	static auto &result = *new Store();
	return result;
}

[[nodiscard]] QString Folder() {
	return cWorkingDir() + u"tdata/exd_ai_topics/"_q;
}

[[nodiscard]] std::optional<QByteArray> ReadFile(const QString &path) {
	const auto key = Secure::AppKey();
	if (!key) {
		return std::nullopt;
	}
	const auto records = Secure::Read(path, key);
	if (!records.valid) {
		return std::nullopt;
	}
	return !records.legacy.isEmpty()
		? records.legacy
		: records.list.empty()
		? QByteArray()
		: records.list.front();
}

void WriteFile(const QString &path, const QByteArray &data) {
	if (const auto key = Secure::AppKey()) {
		QDir().mkpath(Folder());
		Secure::Write(path, { data }, key);
	}
}

[[nodiscard]] AiTopic &General() {
	auto &list = Data().list;
	const auto i = ranges::find(list, true, &AiTopic::general);
	if (i != end(list)) {
		return *i;
	}
	list.insert(begin(list), AiTopic{
		.id = AiGeneralTopic(),
		.general = true,
	});
	return list.front();
}

void Load() {
	auto &data = Data();
	if (data.loaded) {
		return;
	}
	const auto bytes = ReadFile(Folder() + u"index"_q);
	if (!bytes) {
		General();
		return;
	}
	data.loaded = true;
	data.list.clear();
	for (const auto &entry : QJsonDocument::fromJson(*bytes).array()) {
		const auto object = entry.toObject();
		const auto id = object.value(u"id"_q).toString();
		if (id.isEmpty()) {
			continue;
		}
		data.list.push_back({
			.id = id,
			.title = object.value(u"title"_q).toString(),
			.preview = object.value(u"preview"_q).toString(),
			.icon = object.value(u"icon"_q).toString(),
			.path = object.value(u"path"_q).toString(),
			.date = TimeId(object.value(u"date"_q).toInteger()),
			.pinned = object.value(u"pinned"_q).toBool(),
			.port = object.value(u"port"_q).toBool(),
			.general = (id == AiGeneralTopic()),
		});
	}
	General();
}

void Save() {
	if (!Data().loaded) {
		return;
	}
	auto list = QJsonArray();
	for (const auto &topic : Data().list) {
		list.push_back(QJsonObject{
			{ u"id"_q, topic.id },
			{ u"title"_q, topic.title },
			{ u"preview"_q, topic.preview },
			{ u"icon"_q, topic.icon },
			{ u"path"_q, topic.path },
			{ u"date"_q, qint64(topic.date) },
			{ u"pinned"_q, topic.pinned },
			{ u"port"_q, topic.port },
		});
	}
	WriteFile(
		Folder() + u"index"_q,
		QJsonDocument(list).toJson(QJsonDocument::Compact));
}

void Changed() {
	Save();
	Data().updates.fire({});
}

[[nodiscard]] AiTopic *Find(const QString &id) {
	Load();
	auto &list = Data().list;
	const auto i = ranges::find(list, id, &AiTopic::id);
	return (i != end(list)) ? &*i : nullptr;
}

[[nodiscard]] QString NewId(const QString &prefix) {
	return prefix
		+ QString::number(base::unixtime::now())
		+ '_'
		+ QString::number(base::RandomValue<uint32>(), 16);
}

[[nodiscard]] QString Short(const QString &text, int limit) {
	const auto line = text.simplified();
	return (line.size() > limit)
		? (line.left(limit).trimmed() + u"..."_q)
		: line;
}

} // namespace

QString AiGeneralTopic() {
	return u"general"_q;
}

std::vector<AiTopic> AiTopics() {
	Load();
	auto result = Data().list;
	ranges::stable_sort(result, [](const AiTopic &a, const AiTopic &b) {
		return (a.general != b.general)
			? a.general
			: (a.pinned != b.pinned)
			? a.pinned
			: (a.date > b.date);
	});
	return result;
}

std::optional<AiTopic> AiTopicFind(const QString &id) {
	const auto topic = Find(id);
	return topic ? std::make_optional(*topic) : std::nullopt;
}

QString AiTopicTitle(const AiTopic &topic) {
	return !topic.title.isEmpty()
		? topic.title
		: topic.general
		? tr::lng_exd_ai_topic_general(tr::now)
		: tr::lng_exd_ai_topic_new(tr::now);
}

rpl::producer<> AiTopicsUpdates() {
	return Data().updates.events();
}

QString AiTopicCreate() {
	Load();
	for (auto &topic : Data().list) {
		if (!topic.general
			&& !topic.port
			&& topic.title.isEmpty()
			&& topic.preview.isEmpty()) {
			topic.date = base::unixtime::now();
			const auto id = topic.id;
			Changed();
			return id;
		}
	}
	const auto id = NewId(u"chat_"_q);
	Data().list.push_back({
		.id = id,
		.date = base::unixtime::now(),
	});
	Changed();
	return id;
}

void AiTopicRename(const QString &id, const QString &title) {
	if (const auto topic = Find(id)) {
		topic->title = title.simplified().left(kTitleLimit * 2);
		Changed();
	}
}

void AiTopicSetPinned(const QString &id, bool pinned) {
	if (const auto topic = Find(id)) {
		topic->pinned = pinned;
		Changed();
	}
}

void AiTopicRemove(const QString &id) {
	const auto topic = Find(id);
	if (!topic || topic->general) {
		return;
	}
	QFile::remove(AiTopicFile(id));
	auto &list = Data().list;
	list.erase(ranges::remove(list, id, &AiTopic::id), end(list));
	Changed();
}

void AiTopicTouch(const QString &id, const QString &text, bool user) {
	if (const auto topic = Find(id)) {
		topic->preview = Short(text, kPreviewLimit);
		if (!text.isEmpty()) {
			topic->date = base::unixtime::now();
		}
		if (user && !topic->general && topic->title.isEmpty()) {
			topic->title = Short(text, kTitleLimit);
		}
		Changed();
	}
}

QString AiTopicFile(const QString &id) {
	return (id == AiGeneralTopic())
		? (cWorkingDir() + u"tdata/exd_ai_chat.json"_q)
		: (Folder() + id);
}

QString AiTopicNewPort() {
	return NewId(u"port_"_q);
}

void AiTopicSavePort(AiTopic topic, const QJsonObject &data) {
	Load();
	topic.port = true;
	topic.preview = Short(topic.preview, kPreviewLimit);
	QDir().mkpath(Folder());
	WriteFile(
		AiTopicFile(topic.id),
		QJsonDocument(data).toJson(QJsonDocument::Compact));
	if (const auto existing = Find(topic.id)) {
		existing->preview = topic.preview;
		existing->path = topic.path;
		existing->icon = topic.icon;
		existing->date = base::unixtime::now();
	} else {
		topic.date = base::unixtime::now();
		Data().list.push_back(std::move(topic));
	}
	Changed();
}

QJsonObject AiTopicLoadPort(const QString &id) {
	const auto bytes = ReadFile(AiTopicFile(id));
	return bytes
		? QJsonDocument::fromJson(*bytes).object()
		: QJsonObject();
}

QString AiTopicByPath(const QString &path) {
	const auto wanted = QFileInfo(path).absoluteFilePath();
	for (const auto &topic : AiTopics()) {
		if (topic.port
			&& !topic.path.isEmpty()
			&& QFileInfo(topic.path).absoluteFilePath() == wanted) {
			return topic.id;
		}
	}
	return QString();
}

} // namespace Exd
