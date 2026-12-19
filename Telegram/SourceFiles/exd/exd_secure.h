#pragma once

namespace MTP {
class AuthKey;
using AuthKeyPtr = std::shared_ptr<AuthKey>;
} // namespace MTP

namespace Exd::Secure {

[[nodiscard]] MTP::AuthKeyPtr AppKey();

[[nodiscard]] bool IsSecretConfigKey(const QString &key);
[[nodiscard]] bool IsSealed(const QString &value);
[[nodiscard]] QString Seal(const QString &value);
[[nodiscard]] std::optional<QString> Unseal(const QString &value);

struct Records {
	std::vector<QByteArray> list;
	QByteArray legacy;
	bool valid = true;
};

[[nodiscard]] Records Read(const QString &path, const MTP::AuthKeyPtr &key);
void Write(
	const QString &path,
	const std::vector<QByteArray> &records,
	const MTP::AuthKeyPtr &key);
void Append(
	const QString &path,
	const QByteArray &record,
	const MTP::AuthKeyPtr &key);

} // namespace Exd::Secure
