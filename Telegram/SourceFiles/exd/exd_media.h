#pragma once

namespace Exd::MediaFiles {

[[nodiscard]] QByteArray ReadPackets(const QString &path);
[[nodiscard]] QString WritePackets(
	const QString &path,
	const QByteArray &description,
	const QByteArray &data);

} // namespace Exd::MediaFiles
