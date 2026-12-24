#pragma once

#include <QtCore/QJsonObject>

namespace Exd {

struct AiTopic {
	QString id;
	QString title;
	QString preview;
	QString icon;
	QString path;
	TimeId date = 0;
	bool pinned = false;
	bool port = false;
	bool general = false;
};

[[nodiscard]] QString AiGeneralTopic();
[[nodiscard]] std::vector<AiTopic> AiTopics();
[[nodiscard]] std::optional<AiTopic> AiTopicFind(const QString &id);
[[nodiscard]] QString AiTopicTitle(const AiTopic &topic);
[[nodiscard]] rpl::producer<> AiTopicsUpdates();

[[nodiscard]] QString AiTopicCreate();
void AiTopicRename(const QString &id, const QString &title);
void AiTopicSetPinned(const QString &id, bool pinned);
void AiTopicRemove(const QString &id);
void AiTopicTouch(const QString &id, const QString &text, bool user);

[[nodiscard]] QString AiTopicFile(const QString &id);
[[nodiscard]] QString AiTopicNewPort();
void AiTopicSavePort(AiTopic topic, const QJsonObject &data);
[[nodiscard]] QJsonObject AiTopicLoadPort(const QString &id);
[[nodiscard]] QString AiTopicByPath(const QString &path);

} // namespace Exd
