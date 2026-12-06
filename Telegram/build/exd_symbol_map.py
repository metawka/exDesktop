import os
import re
import struct
import subprocess
import sys
import zlib

binary = sys.argv[1]
out = sys.argv[2]
mac = '--mac' in sys.argv
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(path):
    with open(os.path.join(root, path), encoding='utf-8') as f:
        return f.read()


base_version = re.search(r'AppVersionStr = "([^"]+)"', read('SourceFiles/core/version.h')).group(1)
update = read('SourceFiles/extera/extera_update.cpp')
build = re.search(r'kExteraBuild = (\d+);', update).group(1)
suffix = re.search(r'kExteraSuffix = "([^"]*)";', update).group(1)
ident = '%s.%s%s' % (base_version, build, suffix)

load_base = 0
if mac:
    load_base = 0x100000000
else:
    segments = subprocess.run(['readelf', '-lW', binary], capture_output=True, text=True).stdout
    loads = [int(m.group(1), 16) for m in re.finditer(r'^\s+LOAD\s+0x[0-9a-f]+\s+0x([0-9a-f]+)', segments, re.M)]
    if loads:
        load_base = min(loads)

listing = subprocess.run(['nm', '-C', '-n', '--defined-only', binary], capture_output=True, text=True).stdout


def simplify(name):
    out = []
    depth = 0
    for ch in name:
        if ch == '<':
            if depth == 0:
                out.append('<>')
            depth += 1
        elif ch == '>':
            depth = max(depth - 1, 0)
        elif depth == 0:
            out.append(ch)
    return ''.join(out)[:160]


entries = {}
for line in listing.splitlines():
    parts = line.split(' ', 2)
    if len(parts) != 3 or parts[1] not in ('t', 'T', 'w', 'W'):
        continue
    try:
        address = int(parts[0], 16) - load_base
    except ValueError:
        continue
    if address < 0 or address > 0xFFFFFFFF:
        continue
    entries.setdefault(address, simplify(parts[2]))

names = {}
blob = bytearray()
table = []
for address in sorted(entries):
    name = entries[address].encode('utf-8', 'replace')
    if name not in names:
        names[name] = len(blob)
        blob += name + b'\0'
    table.append((address, names[name]))
raw = struct.pack('<4sI', b'EXD2', len(ident)) + ident.encode()
raw += struct.pack('<II', len(table), len(blob))
raw += b''.join(struct.pack('<II', a, o) for a, o in table)
raw += bytes(blob)
with open(out, 'wb') as f:
    f.write(struct.pack('>I', len(raw)) + zlib.compress(raw, 9))
print('symbol map', ident, len(table))
