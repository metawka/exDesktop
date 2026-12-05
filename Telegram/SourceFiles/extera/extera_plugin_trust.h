#pragma once

class PeerData;
class ChannelData;

namespace Main {
class Session;
} // namespace Main

namespace Extera::PluginTrust {

struct Source {
	uint64 id = 0;
	QString username;
};

[[nodiscard]] std::vector<Source> Sources();
[[nodiscard]] std::vector<uint64> TrustedChannels();
[[nodiscard]] DocumentId TrustedEmoji();
[[nodiscard]] bool IsTrustedChannel(not_null<PeerData*> peer);
[[nodiscard]] QString Sha256(const QString &path);
[[nodiscard]] bool KpmValid(
	const QString &id,
	const QString &version,
	const QString &hash,
	const QString &signature);
void KpmRemember(const QByteArray &store);
void KpmCheck(const QString &sha256, Fn<void(bool)> done);
[[nodiscard]] bool IsKpmSigned(const QString &path);
void Verify(
	not_null<Main::Session*> session,
	const QString &path,
	Fn<void(bool)> done);
void VerifyForward(
	not_null<Main::Session*> session,
	not_null<ChannelData*> channel,
	MsgId id,
	DocumentId document,
	Fn<void(bool)> done);

} // namespace Extera::PluginTrust
