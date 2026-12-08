import ast
import base64
import io
import os
import re
import struct
import zipfile

# Opcodes

_OPS = {}


def _op(code, name, fmt, kind=None):
    _OPS[code] = (name, fmt, kind)


for _c, _n, _f in ((0x00, "nop", "10x"), (0x01, "move", "12x"), (0x02, "move/from16", "22x"), (0x03, "move/16", "32x"),
                   (0x04, "move-wide", "12x"), (0x05, "move-wide/from16", "22x"), (0x06, "move-wide/16", "32x"),
                   (0x07, "move-object", "12x"), (0x08, "move-object/from16", "22x"),
                   (0x09, "move-object/16", "32x"), (0x0a, "move-result", "11x"), (0x0b, "move-result-wide", "11x"),
                   (0x0c, "move-result-object", "11x"), (0x0d, "move-exception", "11x"),
                   (0x0e, "return-void", "10x"), (0x0f, "return", "11x"), (0x10, "return-wide", "11x"),
                   (0x11, "return-object", "11x"), (0x12, "const/4", "11n"), (0x13, "const/16", "21s"),
                   (0x14, "const", "31i"), (0x15, "const/high16", "21h"), (0x16, "const-wide/16", "21s"),
                   (0x17, "const-wide/32", "31i"), (0x18, "const-wide", "51l"), (0x19, "const-wide/high16", "21hw"),
                   (0x1d, "monitor-enter", "11x"), (0x1e, "monitor-exit", "11x"), (0x21, "array-length", "12x"),
                   (0x26, "fill-array-data", "31t"), (0x27, "throw", "11x"), (0x28, "goto", "10t"),
                   (0x29, "goto/16", "20t"), (0x2a, "goto/32", "30t"), (0x2b, "packed-switch", "31t"),
                   (0x2c, "sparse-switch", "31t")):
    _op(_c, _n, _f)
_op(0x1a, "const-string", "21c", "string")
_op(0x1b, "const-string/jumbo", "31c", "string")
_op(0x1c, "const-class", "21c", "type")
_op(0x1f, "check-cast", "21c", "type")
_op(0x20, "instance-of", "22c", "type")
_op(0x22, "new-instance", "21c", "type")
_op(0x23, "new-array", "22c", "type")
_op(0x24, "filled-new-array", "35c", "type")
_op(0x25, "filled-new-array/range", "3rc", "type")
for _i, _n in enumerate(("cmpl-float", "cmpg-float", "cmpl-double", "cmpg-double", "cmp-long")):
    _op(0x2d + _i, _n, "23x")
for _i, _n in enumerate(("eq", "ne", "lt", "ge", "gt", "le")):
    _op(0x32 + _i, "if-" + _n, "22t")
    _op(0x38 + _i, "if-" + _n + "z", "21t")
_SUFFIX = ("", "-wide", "-object", "-boolean", "-byte", "-char", "-short")
for _i, _s in enumerate(_SUFFIX):
    _op(0x44 + _i, "aget" + _s, "23x")
    _op(0x4b + _i, "aput" + _s, "23x")
    _op(0x52 + _i, "iget" + _s, "22c", "field")
    _op(0x59 + _i, "iput" + _s, "22c", "field")
    _op(0x60 + _i, "sget" + _s, "21c", "field")
    _op(0x67 + _i, "sput" + _s, "21c", "field")
for _i, _n in enumerate(("virtual", "super", "direct", "static", "interface")):
    _op(0x6e + _i, "invoke-" + _n, "35c", "method")
    _op(0x74 + _i, "invoke-" + _n + "/range", "3rc", "method")
for _i, _n in enumerate(("neg-int", "not-int", "neg-long", "not-long", "neg-float", "neg-double", "int-to-long",
                         "int-to-float", "int-to-double", "long-to-int", "long-to-float", "long-to-double",
                         "float-to-int", "float-to-long", "float-to-double", "double-to-int", "double-to-long",
                         "double-to-float", "int-to-byte", "int-to-char", "int-to-short")):
    _op(0x7b + _i, _n, "12x")
_BIN = [n + "-int" for n in ("add", "sub", "mul", "div", "rem", "and", "or", "xor", "shl", "shr", "ushr")] \
    + [n + "-long" for n in ("add", "sub", "mul", "div", "rem", "and", "or", "xor", "shl", "shr", "ushr")] \
    + [n + "-float" for n in ("add", "sub", "mul", "div", "rem")] \
    + [n + "-double" for n in ("add", "sub", "mul", "div", "rem")]
for _i, _n in enumerate(_BIN):
    _op(0x90 + _i, _n, "23x")
    _op(0xb0 + _i, _n + "/2addr", "12x")
for _i, _n in enumerate(("add-int", "rsub-int", "mul-int", "div-int", "rem-int", "and-int", "or-int", "xor-int")):
    _op(0xd0 + _i, _n + "/lit16", "22s")
for _i, _n in enumerate(("add-int", "rsub-int", "mul-int", "div-int", "rem-int", "and-int", "or-int", "xor-int",
                         "shl-int", "shr-int", "ushr-int")):
    _op(0xd8 + _i, _n + "/lit8", "22b")
_op(0xfa, "invoke-polymorphic", "45cc", "method")
_op(0xfb, "invoke-polymorphic/range", "4rcc", "method")
_op(0xfc, "invoke-custom", "35c", "callsite")
_op(0xfd, "invoke-custom/range", "3rc", "callsite")
_op(0xfe, "const-method-handle", "21c", "handle")
_op(0xff, "const-method-type", "21c", "proto")

_SIZES = {"10x": 1, "12x": 1, "11n": 1, "11x": 1, "10t": 1, "20t": 2, "22x": 2, "21t": 2, "21s": 2, "21h": 2,
          "21hw": 2, "21c": 2, "23x": 2, "22b": 2, "22t": 2, "22s": 2, "22c": 2, "32x": 3, "30t": 3, "31t": 3,
          "31i": 3, "31c": 3, "35c": 3, "3rc": 3, "45cc": 4, "4rcc": 4, "51l": 5}

_ACCESS = ((0x1, "public"), (0x2, "private"), (0x4, "protected"), (0x8, "static"), (0x10, "final"),
           (0x20, "synchronized"), (0x40, "bridge"), (0x80, "varargs"), (0x100, "native"), (0x200, "interface"),
           (0x400, "abstract"), (0x1000, "synthetic"), (0x4000, "enum"), (0x10000, "constructor"))


def _s(value, bits):
    sign = 1 << (bits - 1)
    return (value & (sign - 1)) - (value & sign)


# Reader

class _Dex:
    def __init__(self, data):
        if data[:4] != b"dex\n":
            raise ValueError("not a dex file")
        self.data = data
        u = lambda off: struct.unpack_from("<I", data, off)[0]
        self.strings = [self._string(u(u(0x3C) + 4 * i)) for i in range(u(0x38))]
        self.types = [self.strings[u(u(0x44) + 4 * i)] for i in range(u(0x40))]
        self.protos = []
        for i in range(u(0x48)):
            base = u(0x4C) + 12 * i
            ret = self.types[u(base + 4)]
            self.protos.append((self._type_list(u(base + 8)), ret))
        self.fields = []
        for i in range(u(0x50)):
            base = u(0x54) + 8 * i
            cls, typ = struct.unpack_from("<HH", data, base)
            self.fields.append((self.types[cls], self.strings[u(base + 4)], self.types[typ]))
        self.methods = []
        for i in range(u(0x58)):
            base = u(0x5C) + 8 * i
            cls, proto = struct.unpack_from("<HH", data, base)
            self.methods.append((self.types[cls], self.strings[u(base + 4)], self.protos[proto]))
        self.class_defs = [struct.unpack_from("<8I", data, u(0x64) + 32 * i) for i in range(u(0x60))]

    def _uleb(self, off):
        result, shift = 0, 0
        while True:
            byte = self.data[off]
            off += 1
            result |= (byte & 0x7F) << shift
            if byte < 0x80:
                return result, off
            shift += 7

    def _string(self, off):
        _, off = self._uleb(off)
        end = self.data.index(b"\x00", off)
        return self.data[off:end].replace(b"\xc0\x80", b"\x00").decode("utf-8", "replace")

    def _type_list(self, off):
        if not off:
            return []
        size = struct.unpack_from("<I", self.data, off)[0]
        return [self.types[struct.unpack_from("<H", self.data, off + 4 + 2 * i)[0]] for i in range(size)]

    def method_ref(self, idx):
        cls, name, (params, ret) = self.methods[idx]
        return "%s->%s(%s)%s" % (cls, name, "".join(params), ret)

    def field_ref(self, idx):
        cls, name, typ = self.fields[idx]
        return "%s->%s:%s" % (cls, name, typ)

    def ref(self, kind, idx):
        try:
            if kind == "string":
                return repr(self.strings[idx])
            if kind == "type":
                return self.types[idx]
            if kind == "field":
                return self.field_ref(idx)
            if kind == "method":
                return self.method_ref(idx)
            if kind == "proto":
                params, ret = self.protos[idx]
                return "(%s)%s" % ("".join(params), ret)
        except IndexError:
            pass
        return "%s@%d" % (kind, idx)


def _flags(value):
    return " ".join(name for bit, name in _ACCESS if value & bit)


def _head(*parts):
    return " ".join(part for part in parts if part)


def _regs(values):
    return "{" + ", ".join("v%d" % r for r in values) + "}"


def _insn(dex, units, pc):
    w0 = units[pc]
    op = w0 & 0xFF
    if op == 0x00 and w0 in (0x0100, 0x0200, 0x0300):
        if w0 == 0x0100:
            size = units[pc + 1]
            return "packed-switch-payload", size * 2 + 4
        if w0 == 0x0200:
            size = units[pc + 1]
            return "sparse-switch-payload", size * 4 + 2
        width = units[pc + 1]
        size = units[pc + 2] | (units[pc + 3] << 16)
        return "array-payload", (size * width + 1) // 2 + 4
    info = _OPS.get(op)
    if info is None:
        return "unused-%02x" % op, 1
    name, fmt, kind = info
    length = _SIZES[fmt]
    w = units[pc:pc + length] + [0] * (length - len(units[pc:pc + length]))
    a4, b4, aa = (w0 >> 8) & 0xF, w0 >> 12, w0 >> 8
    if fmt == "10x":
        text = ""
    elif fmt == "12x":
        text = "v%d, v%d" % (a4, b4)
    elif fmt == "11n":
        text = "v%d, #%d" % (a4, _s(b4, 4))
    elif fmt == "11x":
        text = "v%d" % aa
    elif fmt == "10t":
        text = ":%04x" % (pc + _s(aa, 8))
    elif fmt == "20t":
        text = ":%04x" % (pc + _s(w[1], 16))
    elif fmt == "22x":
        text = "v%d, v%d" % (aa, w[1])
    elif fmt == "21t":
        text = "v%d, :%04x" % (aa, pc + _s(w[1], 16))
    elif fmt == "21s":
        text = "v%d, #%d" % (aa, _s(w[1], 16))
    elif fmt == "21h":
        text = "v%d, #0x%x" % (aa, w[1] << 16)
    elif fmt == "21hw":
        text = "v%d, #0x%x" % (aa, w[1] << 48)
    elif fmt == "21c":
        text = "v%d, %s" % (aa, dex.ref(kind, w[1]))
    elif fmt == "23x":
        text = "v%d, v%d, v%d" % (aa, w[1] & 0xFF, w[1] >> 8)
    elif fmt == "22b":
        text = "v%d, v%d, #%d" % (aa, w[1] & 0xFF, _s(w[1] >> 8, 8))
    elif fmt == "22t":
        text = "v%d, v%d, :%04x" % (a4, b4, pc + _s(w[1], 16))
    elif fmt == "22s":
        text = "v%d, v%d, #%d" % (a4, b4, _s(w[1], 16))
    elif fmt == "22c":
        text = "v%d, v%d, %s" % (a4, b4, dex.ref(kind, w[1]))
    elif fmt == "32x":
        text = "v%d, v%d" % (w[1], w[2])
    elif fmt == "30t":
        text = ":%04x" % (pc + _s(w[1] | (w[2] << 16), 32))
    elif fmt == "31t":
        text = "v%d, :%04x" % (aa, pc + _s(w[1] | (w[2] << 16), 32))
    elif fmt == "31i":
        text = "v%d, #%d" % (aa, _s(w[1] | (w[2] << 16), 32))
    elif fmt == "31c":
        text = "v%d, %s" % (aa, dex.ref(kind, w[1] | (w[2] << 16)))
    elif fmt in ("35c", "45cc"):
        count = w0 >> 12
        regs = [w[2] & 0xF, (w[2] >> 4) & 0xF, (w[2] >> 8) & 0xF, w[2] >> 12, a4][:count]
        text = "%s, %s" % (_regs(regs), dex.ref(kind, w[1]))
    elif fmt in ("3rc", "4rcc"):
        regs = list(range(w[2], w[2] + aa))
        text = "%s, %s" % (_regs(regs), dex.ref(kind, w[1]))
    elif fmt == "51l":
        value = w[1] | (w[2] << 16) | (w[3] << 32) | (w[4] << 48)
        text = "v%d, #%d" % (aa, _s(value, 64))
    else:
        text = ""
    return (name + " " + text).rstrip(), length


def _code(dex, off, out, limit):
    regs, ins, outs, tries, debug, size = struct.unpack_from("<HHHHII", dex.data, off)
    units = list(struct.unpack_from("<%dH" % size, dex.data, off + 16))
    out.append("    .registers %d" % regs)
    pc = 0
    while pc < size and limit[0] > 0:
        try:
            text, length = _insn(dex, units, pc)
        except Exception:
            text, length = "<undecodable>", 1
        out.append("    %04x: %s" % (pc, text))
        limit[0] -= len(out[-1])
        pc += max(1, length)


def disassemble(data, limit=4 * 1024 * 1024):
    dex = _Dex(bytes(data))
    out = []
    budget = [limit]
    for cdef in dex.class_defs:
        cls_idx, access, super_idx, interfaces_off, source_idx, _, data_off, _ = cdef
        out.append(_head(".class", _flags(access), dex.types[cls_idx]))
        if super_idx != 0xFFFFFFFF:
            out.append(".super %s" % dex.types[super_idx])
        for iface in dex._type_list(interfaces_off):
            out.append(".implements %s" % iface)
        if source_idx != 0xFFFFFFFF:
            out.append(".source %r" % dex.strings[source_idx])
        if data_off:
            sizes = []
            pos = data_off
            for _ in range(4):
                value, pos = dex._uleb(pos)
                sizes.append(value)
            for group in range(2):
                idx = 0
                for _ in range(sizes[group]):
                    diff, pos = dex._uleb(pos)
                    flags, pos = dex._uleb(pos)
                    idx += diff
                    out.append(_head(".field", _flags(flags), dex.field_ref(idx)))
            for group in range(2, 4):
                idx = 0
                for _ in range(sizes[group]):
                    diff, pos = dex._uleb(pos)
                    flags, pos = dex._uleb(pos)
                    code_off, pos = dex._uleb(pos)
                    idx += diff
                    out.append("")
                    out.append(_head(".method", _flags(flags), dex.method_ref(idx)))
                    if code_off:
                        _code(dex, code_off, out, budget)
                    out.append(".end method")
        out.append(".end class")
        out.append("")
        if budget[0] <= 0:
            out.append("<output truncated>")
            break
    return "\n".join(out)


# Plugin files

_TEXT_EXT = (".py", ".json", ".txt", ".md", ".xml", ".yml", ".yaml", ".properties", ".kt", ".java", ".smali",
             ".toml", ".cfg", ".ini")


def _embedded(source):
    found = []
    try:
        tree = ast.parse(source)
    except SyntaxError:
        return found
    for node in ast.walk(tree):
        if not isinstance(node, ast.Constant) or not isinstance(node.value, (str, bytes)) or len(node.value) < 200:
            continue
        value = node.value
        if isinstance(value, bytes) and value[:4] == b"dex\n":
            found.append(value)
            continue
        text = value.decode("latin-1") if isinstance(value, bytes) else value
        compact = re.sub(r"\s+", "", text)
        if not re.fullmatch(r"[A-Za-z0-9+/=_-]+", compact or "-"):
            continue
        try:
            raw = base64.b64decode(compact + "=" * (-len(compact) % 4), altchars=b"-_" if "-" in compact or "_" in compact else None)
        except Exception:
            continue
        if raw[:4] == b"dex\n":
            found.append(raw)
        elif raw[:2] == b"PK":
            try:
                archive = zipfile.ZipFile(io.BytesIO(raw))
                for name in archive.namelist():
                    if name.endswith(".dex"):
                        found.append(archive.read(name))
            except Exception:
                pass
    return found


def _dex_section(title, raw, parts):
    parts.append("# ===== %s (DEX, %d bytes) =====" % (title, len(raw)))
    try:
        parts.append(disassemble(raw, 600 * 1024))
    except Exception as e:
        parts.append("<DEX could not be read: %s>" % e)


def code_text(path, include_dex=True):
    with open(path, "rb") as f:
        data = f.read()
    parts = []
    if data[:2] == b"PK":
        archive = zipfile.ZipFile(io.BytesIO(data))
        for name in sorted(archive.namelist()):
            if name.endswith("/"):
                continue
            raw = archive.read(name)
            if name.lower().endswith(_TEXT_EXT):
                parts.append("# ===== %s =====" % name)
                parts.append(raw.decode("utf-8", "replace"))
            elif name.lower().endswith(".dex"):
                if include_dex:
                    _dex_section(name, raw, parts)
            else:
                parts.append("# ===== %s (binary, %d bytes) =====" % (name, len(raw)))
        return "\n".join(parts)
    source = data.decode("utf-8", "replace")
    if not include_dex:
        return source
    parts.append(source)
    for index, raw in enumerate(_embedded(source)):
        _dex_section("embedded DEX %d" % (index + 1), raw, parts)
    return "\n".join(parts)


def dex_text(path):
    with open(path, "rb") as f:
        data = f.read()
    parts = []
    if data[:2] == b"PK":
        archive = zipfile.ZipFile(io.BytesIO(data))
        for name in sorted(archive.namelist()):
            if name.lower().endswith(".dex"):
                _dex_section(name, archive.read(name), parts)
    else:
        for index, raw in enumerate(_embedded(data.decode("utf-8", "replace"))):
            _dex_section("embedded DEX %d" % (index + 1), raw, parts)
    return "\n".join(parts)
