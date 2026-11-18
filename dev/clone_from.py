"""Clone one PoP port repo's tracked infrastructure into a new one with mechanical renames.

usage: clone_from.py <src repo> <src id> <src Suffix> "<src title>" <dest repo> <id> <Suffix> "<title>"
Generated trees (src, decompiled, port/gen) are skipped; game-specific files must be rewritten.
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

src, sid, ssuf, stitle, dest, gid, suffix, title = sys.argv[1:9]
SRC, dest = Path(src), Path(dest)
files = subprocess.run(["git", "ls-files"], cwd=SRC, capture_output=True, text=True, check=True).stdout.splitlines()
skip = (f"{sid}/src/", f"{sid}/decompiled/", f"{sid}/port/gen/")
RULES = [
    (f"pop_{sid}", f"pop_{gid}"),
    (f"PrinceOfPersia{ssuf}", f"PrinceOfPersia{suffix}"),
    (f"pop-{sid}-remastered", f"pop-{gid}-remastered"),
    (re.escape(stitle), title),
    (f"{sid}/", f"{gid}/"),
    (f'"{sid}"', f'"{gid}"'),
    (f"{sid}_ref_", f"{gid}_ref_"),
]
for rel in files:
    if rel.startswith(skip):
        continue
    nrel = re.sub(f"^{sid}/", f"{gid}/", rel).replace(f"pop_{sid}", f"pop_{gid}")
    out = dest / nrel
    out.parent.mkdir(parents=True, exist_ok=True)
    s = SRC / rel
    if s.suffix in (".jpg", ".ico", ".png", ".jar"):
        shutil.copyfile(s, out)
        continue
    text = s.read_text(encoding="utf-8")
    for a, b in RULES:
        text = re.sub(a, b, text)
    bs = chr(92)
    text = re.sub(r'(?<![A-Za-z0-9_])' + sid + bs*2, lambda m: gid + bs, text)   # Windows paths: tt\x -> fs\x (the backslash itself kept)
    out.write_text(text, encoding="utf-8", newline="")
shutil.copyfile(SRC / "tools" / "vineflower.jar", dest / "tools" / "vineflower.jar")
(dest / "tools" / "midp-stubs").mkdir(parents=True, exist_ok=True)
for j in (SRC / "tools" / "midp-stubs").glob("*.jar"):
    shutil.copyfile(j, dest / "tools" / "midp-stubs" / j.name)
print("cloned", len(files), "files ->", dest)
