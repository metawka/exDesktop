#!/usr/bin/env python3
import re

base = 'tdesktop/Telegram/ThirdParty/tgcalls/tgcalls/'
files = [
    'Instance.h',
    'FakeAudioDeviceModule.h',
    'group/GroupInstanceImpl.h',
]
include = '#include "api/scoped_refptr.h"\n'

for name in files:
    path = base + name
    with open(path, 'r') as f:
        content = f.read()
    if include in content:
        continue
    match = re.search(r'^#include [<"].*$', content, re.M)
    if not match:
        raise SystemExit('No include in ' + path)
    content = content[:match.start()] + include + content[match.start():]
    with open(path, 'w') as f:
        f.write(content)
    print('Patched ' + name)
