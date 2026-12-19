#include "exd/exd_secure.h"
#include "exd/exd_config.h"
#include "mtproto/mtproto_auth_key.h"
#include <QtCore/QTemporaryDir>
#include <QtCore/QFile>
#include <QtCore/QDataStream>
#include <QtCore/QJsonDocument>
#include <openssl/crypto.h>

int main(int, char**) {
	OPENSSL_init_crypto(OPENSSL_INIT_NO_ATEXIT, nullptr);
	using namespace Exd::Secure;
	auto dir = QTemporaryDir();
	if (!dir.isValid()) return 1;
	const auto path = dir.filePath(u"history"_q);
	const auto key = std::make_shared<MTP::AuthKey>(MTP::AuthKey::Data{});
	const auto first = QByteArray("hello storage test");
	const auto second = QByteArray("second test");
	const auto raw = [&] {
		auto file = QFile(path);
		if (!file.open(QIODevice::ReadOnly)) return QByteArray();
		return file.readAll();
	};
	Write(path, {first}, nullptr);
	if (QFile::exists(path)) return 2;
	Write(path, {first}, key);
	const auto before = raw();
	if (!before.startsWith("EXDS") || before.contains(first)) return 3;
	Append(path, second, nullptr);
	Write(path, {second}, nullptr);
	if (raw() != before || Read(path, nullptr).valid) return 4;
	Append(path, second, key);
	const auto records = Read(path, key);
	if (!records.valid || records.list != std::vector<QByteArray>{first, second}) return 5;
	auto file = QFile(path);
	if (!file.open(QIODevice::WriteOnly)) return 6;
	file.write("EXDS", 4);
	auto stream = QDataStream(&file);
	stream.setVersion(QDataStream::Qt_5_1);
	stream << qint8(1) << first;
	file.close();
	Append(path, second, key);
	if (raw().contains(first) || Read(path, key).list != records.list) return 7;
	if (!file.open(QIODevice::ReadWrite) || !file.resize(file.size() - 2)) return 8;
	file.close();
	if (Read(path, key).valid) return 9;
	if (!file.open(QIODevice::WriteOnly)) return 10;
	file.write(first);
	file.close();
	if (Read(path, key).legacy != first) return 11;
	Append(path, second, key);
	if (raw() != first) return 12;
	for (const auto &name : { u"guard_llm_key"_q, u"port_llm_key"_q,
			u"ai_chat_key"_q, u"ai_chat_llm_key"_q }) {
		if (!IsSecretConfigKey(name)) return 13;
	}
	if (IsSecretConfigKey(u"player_lyrics"_q)) return 14;
	Exd::AllowGhostRead(123);
	if (Exd::ConsumeGhostRead(456)
		|| !Exd::ConsumeGhostRead(123)
		|| Exd::ConsumeGhostRead(123)) return 15;
	if (!dir.isValid() || !QDir(dir.path()).mkdir(u"tdata"_q)) return 16;
	auto config = QFile(dir.filePath(u"tdata/exd.json"_q));
	if (!config.open(QIODevice::WriteOnly)) return 17;
	const auto fixture = QByteArray(
		R"({"ai_chat_key":"test-only","player_lyrics":false})");
	config.write(fixture);
	config.close();
	auto &settings = Exd::Config::Instance();
	settings.setWorkingDir(dir.path() + '/');
	const auto exported = QJsonDocument::fromJson(settings.exportJson()).object();
	if (exported.contains(u"ai_chat_key"_q)
		|| exported.value(u"player_lyrics"_q).toBool(true)) return 18;
	settings.saveNow();
	if (!config.open(QIODevice::ReadOnly) || config.readAll() != fixture) return 19;
	return 0;
}
