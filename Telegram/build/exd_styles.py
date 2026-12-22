import re
import sys
from pathlib import Path

output, roots = Path(sys.argv[1]), [Path(p) for p in sys.argv[2:]]
SIMPLE = {"int": "Int", "bool": "Bool", "double": "Double", "QString": "String", "style::string": "String",
          "style::color": "Color", "style::margins": "Margins", "style::point": "Point", "style::size": "Size",
          "style::font": "Font", "style::icon": "Icon", "style::align": "Align"}
headers, structs, entries = [], {}, []
for root in roots:
    for path in sorted((root / "styles").glob("style_*.h")):
        text = path.read_text(encoding="utf-8")
        headers.append(path.name)
        for match in re.finditer(r"^struct (\w+) \{\n(.*?)^\};", text, re.M | re.S):
            fields = [line.strip().rstrip(";").rsplit(" ", 1) for line in match[2].split("\n") if line.strip()]
            structs[match[1]] = fields
        entries += re.findall(r"^extern const (.+?) &(\w+);", text, re.M)
index = {name: i for i, name in enumerate(structs)}
skipped = []


def kind(name):
    if name in SIMPLE:
        return "Kind::" + SIMPLE[name], -1
    short = name.replace("style::", "")
    if short in index:
        return "Kind::Struct", index[short]
    skipped.append(name)
    return None, -1


lines = ['#include "stdafx.h"', '#include "exd/exd_styles.h"', ""]
lines += ['#include "styles/%s"' % name for name in headers]
lines += ["", "#include <cstddef>", "", "#ifdef __clang__", '#pragma clang diagnostic ignored "-Winvalid-offsetof"',
          "#endif // __clang__", "", "namespace Exd::Styles {", "namespace {", ""]
for name, fields in structs.items():
    lines.append("const Field Fields_%s[] = {" % name)
    for type_, field in fields:
        value, nested = kind(type_)
        if value:
            lines.append('	{ "%s", %s, int(offsetof(style::%s, %s)), %d },' % (field, value, name, field, nested))
    lines += ["	{ nullptr, Kind::Int, 0, -1 },", "};"]
lines += ["", "const Struct Structs[] = {"]
lines += ['	{ "%s", Fields_%s },' % (name, name) for name in structs]
lines += ["};", "", "} // namespace", "", "const Struct *StructAt(int index) {", "	return &Structs[index];", "}", ""]
chunks = [entries[i:i + 500] for i in range(0, len(entries), 500)]
for number, chunk in enumerate(chunks):
    lines.append("static void Fill%d(std::vector<Entry> &to) {" % number)
    for type_, name in chunk:
        value, nested = kind(type_)
        if value:
            lines.append('	to.push_back({ "%s", %s, (void*)&st::%s, %d });' % (name, value, name, nested))
    lines += ["}", ""]
lines += ["std::vector<Entry> CollectEntries() {", "	auto result = std::vector<Entry>();",
          "	result.reserve(%d);" % len(entries)]
lines += ["	Fill%d(result);" % number for number in range(len(chunks))]
lines += ["	return result;", "}", "", "} // namespace Exd::Styles", ""]
if skipped:
    sys.exit("exd_styles: unsupported types: " + ", ".join(sorted(set(skipped))))
text = "\n".join(lines)
output.parent.mkdir(parents=True, exist_ok=True)
if not output.exists() or output.read_text(encoding="utf-8") != text:
    output.write_text(text, encoding="utf-8")
print("exd_styles: %d values, %d types" % (len(entries), len(structs)))
