#!/usr/bin/env python3
"""Generate native engine sources from the reference Java.

    j2pk translate              # <id>/src -> <id>/port/gen (the shipped game)
    j2pk translate --vanilla    # unpatched translation -> <id>/analysis/gen_vanilla

Steps: copy <id>/src/*.java to a scratch directory, apply the asserting port patches in
tools/port_patches.py (every entry must match its stated number of times), add tools/port_java,
compile-check against the MIDP stubs, then translate the classes in port.json's "emit" (+ port
classes) to C++17 with kit/java/J2Cpp.java.

The reference tree <id>/src is never modified. <id>/port/gen is generated; do not edit it.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from . import javatools
from .config import KIT, game_module

EXPORTS = [f"--add-exports=jdk.compiler/com.sun.tools.javac.{p}=ALL-UNNAMED" for p in ("api", "code", "tree", "util")]


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def main(port, argv) -> int:
    vanilla = "--vanilla" in argv
    ROOT = port.root
    src, port_java, out = port.src, port.tools / "port_java", port.gen
    patches = game_module(port, "port_patches")
    PORT_PATCHES = patches.PORT_PATCHES if patches else []
    NATIVE_STUBS = set(port.native_stubs)
    EMIT = ",".join(port.emit)
    if vanilla:
        out = port.analysis / "gen_vanilla"
    java = Path(javatools.find_java())
    javac = javatools.jdk_tool("javac")
    classpath = javatools.classpath(port.stubs)
    with tempfile.TemporaryDirectory(prefix="pop_port_") as tmp:
        tmp = Path(tmp)
        work, tool = tmp / "src", tmp / "tool"
        work.mkdir()
        tool.mkdir()
        texts = {p.name: p.read_text(encoding="utf-8") for p in sorted(src.glob("*.java"))}
        extra = []
        if not vanilla:
            for fname, old, new, count in PORT_PATCHES:
                found = texts[fname].count(old)
                if found != count:
                    sys.exit(f"port patch expected {count} match(es), found {found} in {fname}: {old[:70]!r}")
                texts[fname] = texts[fname].replace(old, new)
            for path in sorted(port_java.glob("*.java")):
                texts[path.name] = path.read_text(encoding="utf-8")
                if path.stem not in NATIVE_STUBS:
                    extra.append(path.stem)
        for name, text in texts.items():
            (work / name).write_text(text, encoding="utf-8", newline="\n")
        run([javac, *EXPORTS, "-nowarn", "-d", tool, KIT / "java" / "J2Cpp.java"])
        emit = ",".join([*extra, EMIT])
        out.mkdir(parents=True, exist_ok=True)
        staging = tmp / "gen"
        run([java, *EXPORTS, "-cp", tool, "J2Cpp", classpath, staging, emit, *sorted(work.glob("*.java"))])
        for old in list(out.glob("*.cpp")) + list(out.glob("*.h")):
            old.unlink()
        for f in sorted(staging.iterdir()):
            shutil.copyfile(f, out / f.name)
        print(f"wrote {len(list(staging.iterdir()))} files -> {out.relative_to(ROOT)}")
    return 0
