#pragma once

#include "ui/style/style_icon_packs.h"

namespace Exd::IconPacks {

struct Pack {
	QString id;
	QString name;
	QString author;
	QString version;
	style::IconFiles files;
	int base = 1;
	bool builtin = false;
};

struct ReadResult {
	std::optional<Pack> pack;
	QString error;
	int skipped = 0;
};

// Active
void Apply();
void ApplyLive();
[[nodiscard]] QString BaseId();
void SetBase(const QString &id);
[[nodiscard]] QStringList Layers();
void SetLayer(const QString &id, bool enabled);
[[nodiscard]] rpl::producer<> Changes();

// Packs
[[nodiscard]] const std::vector<Pack> &BuiltIn();
[[nodiscard]] std::vector<Pack> Installed();
[[nodiscard]] std::optional<Pack> Find(const QString &id);
[[nodiscard]] QString NewId(const QString &name);
[[nodiscard]] bool Save(const Pack &pack);
void Remove(const QString &id);

// Files
[[nodiscard]] bool IsPackFile(const QString &path);
[[nodiscard]] ReadResult Read(const QByteArray &data);
[[nodiscard]] ReadResult ReadFile(const QString &path);
[[nodiscard]] QByteArray Export(const Pack &pack);
[[nodiscard]] QString ExportFile(const Pack &pack);

// Icons
struct Glyph {
	QString name;
	std::vector<QString> keys;
};
[[nodiscard]] const std::vector<Glyph> &Glyphs();

} // namespace Exd::IconPacks
