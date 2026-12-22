#pragma once

#include "ui/style/style_core.h"

class QJsonObject;

namespace Exd::Styles {

enum class Kind {
	Int,
	Bool,
	Double,
	String,
	Color,
	Margins,
	Point,
	Size,
	Font,
	Icon,
	Align,
	Struct,
};

struct Field {
	const char *name = nullptr;
	Kind kind = Kind::Int;
	int offset = 0;
	int nested = -1;
};

struct Struct {
	const char *name = nullptr;
	const Field *fields = nullptr;
};

struct Entry {
	const char *name = nullptr;
	Kind kind = Kind::Int;
	void *data = nullptr;
	int nested = -1;
};

[[nodiscard]] const Struct *StructAt(int index);
[[nodiscard]] std::vector<Entry> CollectEntries();

[[nodiscard]] QJsonObject Run(const QJsonObject &data);
[[nodiscard]] bool ForgetOwner(const QString &owner);
void Relayout();
[[nodiscard]] const style::icon *MakeIcon(const QJsonObject &data);

} // namespace Exd::Styles
