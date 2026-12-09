#!/usr/bin/env python3
import sys

path = sys.argv[1] if len(sys.argv) > 1 else 'Libraries/tg_owt/src/third_party/abseil-cpp/absl/base/nullability.h'
old = '#if defined(__clang__) && !defined(__OBJC__)'
new = '#if 0 && defined(__clang__) && !defined(__OBJC__)'

with open(path, 'r', encoding='utf-8') as f:
    content = f.read()
if new in content:
    print('Already patched')
elif content.count(old) == 1:
    with open(path, 'w', encoding='utf-8') as f:
        f.write(content.replace(old, new))
    print('Patched nullability.h')
else:
    raise SystemExit('Unexpected nullability.h')
