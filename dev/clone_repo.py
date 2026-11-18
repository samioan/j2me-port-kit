"""Clone pop-sot-remastered's infrastructure into a new PoP repo with mechanical renames.

usage: clone_repo.py <dest repo> <id> <LauncherSuffix> "<Title>"
  id: ww / tt / fs (directory and exe suffix); LauncherSuffix: WW -> PrinceOfPersiaWW.exe
Game-specific files are copied too and must be rewritten afterwards: glue, game_platform.h,
port_patches.py, port_java/*, EngineOracle.java, check_engine.py scenario, host constants, docs.
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

SRC = Path(r"C:\Users\Admin\Desktop\Projects\pop-sot-remastered")
dest, gid, suffix, title = Path(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]
files = subprocess.run(["git", "ls-files"], cwd=SRC, capture_output=True, text=True, check=True).stdout.splitlines()
skip = ("sot/src/", "sot/decompiled/", "sot/port/gen/")
RULES = [
    (r"pop_sot", f"pop_{gid}"),
    (r"PrinceOfPersiaSoT", f"PrinceOfPersia{suffix}"),
    (r"pop-sot-remastered", f"pop-{gid}-remastered"),
    (r"Prince of Persia: The Sands of Time", title),
    (r"sot/", f"{gid}/"),
    (r"sot\\", f"{gid}\\\\"),
    (r'"sot"', f'"{gid}"'),
    (r"sot_ref_", f"{gid}_ref_"),
]
for rel in files:
    if rel.startswith(skip):
        continue
    nrel = re.sub(r"^sot/", f"{gid}/", rel).replace("pop_sot", f"pop_{gid}")
    out = dest / nrel
    out.parent.mkdir(parents=True, exist_ok=True)
    src = SRC / rel
    if src.suffix in (".jpg", ".ico", ".png", ".jar"):
        shutil.copyfile(src, out)
        continue
    text = src.read_text(encoding="utf-8")
    for a, b in RULES:
        text = re.sub(a, b, text)
    out.write_text(text, encoding="utf-8", newline="")
for extra in ("tools/vineflower.jar",):
    shutil.copyfile(SRC / extra, dest / extra)
(dest / "tools" / "midp-stubs").mkdir(parents=True, exist_ok=True)
for j in (SRC / "tools" / "midp-stubs").glob("*.jar"):
    shutil.copyfile(j, dest / "tools" / "midp-stubs" / j.name)
print("cloned", len(files), "files ->", dest)
