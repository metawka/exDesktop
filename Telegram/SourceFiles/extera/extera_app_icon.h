#pragma once

namespace Extera::AppIcon {

struct Variant {
	QString id;
	QColor from;
	QColor to;
	QColor fg;
	QString image;
};

[[nodiscard]] std::vector<Variant> Variants();
[[nodiscard]] QImage Render(int size, const QString &id, bool square);
[[nodiscard]] QString Title(const QString &id);
[[nodiscard]] QImage Current(int size);
void ApplyToShortcuts();
void Apply();
void MakeDefaultClient();

} // namespace Extera::AppIcon
