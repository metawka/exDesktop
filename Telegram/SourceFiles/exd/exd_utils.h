#pragma once

struct TextWithEntities;

namespace Exd {

[[nodiscard]] QString FormatTime(const QTime &time);
[[nodiscard]] bool HasZalgo(const QString &text);
[[nodiscard]] QString FilterZalgo(QString text);
void FilterZalgo(TextWithEntities &text);
void DetectPeerIds(TextWithEntities &text);
[[nodiscard]] QString NormalizePeerId(QString id);

} // namespace Exd
