#include "exd/exd_secure.h"

#include <QtCore/QSaveFile>

#include "core/application.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "mtproto/mtproto_auth_key.h"
#include "storage/details/storage_file_utilities.h"
#include "storage/storage_account.h"

namespace Exd::Secure {
namespace {

constexpr auto kMagic = "EXDS";
constexpr auto kSealed = "exdenc:";

[[nodiscard]] QByteArray Encrypt(
		const QByteArray &plain,
		const MTP::AuthKeyPtr &key) {
	auto data = Storage::details::EncryptedDescriptor(
		sizeof(quint32) + plain.size());
	data.stream << plain;
	return Storage::details::PrepareEncrypted(data, key);
}

[[nodiscard]] std::optional<QByteArray> Decrypt(
		const QByteArray &encrypted,
		const MTP::AuthKeyPtr &key) {
	auto data = Storage::details::EncryptedDescriptor();
	if (!Storage::details::DecryptLocal(data, encrypted, key)) {
		return std::nullopt;
	}
	auto result = QByteArray();
	data.stream >> result;
	if (data.stream.status() != QDataStream::Ok) {
		return std::nullopt;
	}
	return result;
}

void WriteBlob(
		QDataStream &stream,
		const QByteArray &record,
		const MTP::AuthKeyPtr &key) {
	stream << Encrypt(record, key);
}

} // namespace

MTP::AuthKeyPtr AppKey() {
	if (!Core::IsAppLaunched()) {
		return nullptr;
	}
	const auto &domain = Core::App().domain();
	if (!domain.started()) {
		return nullptr;
	}
	return domain.active().local().peekLegacyLocalKey();
}

bool IsSecretConfigKey(const QString &key) {
	return (key == u"guard_llm_key"_q)
		|| (key == u"port_llm_key"_q)
		|| (key == u"ai_chat_key"_q)
		|| (key == u"ai_chat_llm_key"_q);
}

bool IsSealed(const QString &value) {
	return value.startsWith(QString::fromLatin1(kSealed));
}

QString Seal(const QString &value) {
	const auto key = AppKey();
	if (!key || value.isEmpty() || IsSealed(value)) {
		return value;
	}
	return QString::fromLatin1(kSealed)
		+ QString::fromLatin1(Encrypt(value.toUtf8(), key).toBase64());
}

std::optional<QString> Unseal(const QString &value) {
	if (!IsSealed(value)) {
		return value;
	}
	const auto key = AppKey();
	if (!key) {
		return std::nullopt;
	}
	const auto data = QByteArray::fromBase64(
		value.mid(int(qstrlen(kSealed))).toLatin1());
	if (const auto result = Decrypt(data, key)) {
		return QString::fromUtf8(*result);
	}
	return std::nullopt;
}

Records Read(const QString &path, const MTP::AuthKeyPtr &key) {
	auto result = Records();
	auto file = QFile(path);
	if (!file.open(QIODevice::ReadOnly)) {
		result.valid = !file.exists();
		return result;
	}
	const auto magic = file.read(4);
	if (magic != QByteArray(kMagic)) {
		file.seek(0);
		result.legacy = file.readAll();
		return result;
	}
	auto stream = QDataStream(&file);
	stream.setVersion(QDataStream::Qt_5_1);
	auto plain = qint8();
	stream >> plain;
	if (stream.status() != QDataStream::Ok
		|| (plain != 0 && plain != 1)
		|| (!plain && !key)) {
		result.valid = false;
		return result;
	}
	while (!stream.atEnd()) {
		auto blob = QByteArray();
		stream >> blob;
		if (stream.status() != QDataStream::Ok) {
			result.valid = false;
			break;
		}
		if (plain) {
			result.list.push_back(blob);
		} else if (const auto record = Decrypt(blob, key)) {
			result.list.push_back(*record);
		} else {
			result.valid = false;
			break;
		}
	}
	return result;
}

void Write(
		const QString &path,
		const std::vector<QByteArray> &records,
		const MTP::AuthKeyPtr &key) {
	if (!key) {
		return;
	}
	QDir().mkpath(QFileInfo(path).absolutePath());
	auto file = QSaveFile(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return;
	}
	if (file.write(kMagic, 4) != 4) {
		return;
	}
	auto stream = QDataStream(&file);
	stream.setVersion(QDataStream::Qt_5_1);
	stream << qint8(0);
	for (const auto &record : records) {
		WriteBlob(stream, record, key);
	}
	if (stream.status() == QDataStream::Ok) {
		file.commit();
	}
}

void Append(
		const QString &path,
		const QByteArray &record,
		const MTP::AuthKeyPtr &key) {
	if (!key) {
		return;
	}
	auto existing = QFile(path);
	if (!existing.exists() || existing.size() == 0) {
		Write(path, { record }, key);
		return;
	}
	if (!existing.open(QIODevice::ReadOnly)) {
		return;
	}
	{
		const auto head = existing.read(5);
		existing.close();
		const auto plain = (head.size() == 5) && (head[4] != 0);
		if (head.size() != 5 || !head.startsWith(QByteArray(kMagic))) {
			return;
		}
		if (plain) {
			auto records = Read(path, key);
			if (!records.valid || !records.legacy.isEmpty()) {
				return;
			}
			records.list.push_back(record);
			Write(path, records.list, key);
			return;
		}
	}
	auto file = QFile(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) {
		return;
	}
	auto stream = QDataStream(&file);
	stream.setVersion(QDataStream::Qt_5_1);
	WriteBlob(stream, record, key);
}

} // namespace Exd::Secure
