import json
import subprocess
import sys

NAME = 'trusted_hashes.json'


def key(data):
    hashes = sorted(entry['sha256'] for entry in data.get('hashes', []))
    return hashes, sorted(data.get('scanned', {}))


old = subprocess.run(['git', 'show', 'HEAD:' + NAME], capture_output=True, text=True, encoding='utf-8').stdout
try:
    before = json.loads(old)
except Exception:
    before = {}
with open(NAME, encoding='utf-8') as f:
    after = json.load(f)
sys.exit(0 if key(before) != key(after) else 1)
