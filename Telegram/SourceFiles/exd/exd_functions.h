#pragma once

class QJsonObject;

namespace Exd::Functions {

[[nodiscard]] QJsonObject Run(const QJsonObject &data);
[[nodiscard]] bool ForgetOwner(const QString &owner);

} // namespace Exd::Functions
