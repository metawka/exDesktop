import os
import sys
import types

# Main
here = os.path.dirname(os.path.abspath(__file__))
python_dir = os.path.normpath(os.path.join(here, "..", "SourceFiles", "extera", "python"))
sys.path.insert(0, python_dir)
native = types.ModuleType("_extera")
native.log = lambda text: None
native.run_on_main = lambda fn, delay=0: fn()
sys.modules["_extera"] = native
import _compat
_compat.install()
import exd_porter
body = exd_porter.export_markdown()
targets = sys.argv[1:] or [os.path.join(here, "exd_port_prompt.md")]
for target in targets:
    text = body
    if os.path.basename(target).upper() == "SKILL.MD" and os.path.isfile(target):
        with open(target, encoding="utf-8") as handle:
            old = handle.read()
        if old.startswith("---"):
            end = old.index("---", 3) + 3
            text = old[:end] + "\n\n" + body
    with open(target, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)
    print(target)
