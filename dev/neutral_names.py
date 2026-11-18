"""Rename the Prince of Persia-era names in a port's own sources to the kit's neutral names.

usage: neutral_names.py [--check] <file or dir>...

  namespace pop / pop::     -> namespace j2me / j2me::   (runtime and translated classes)
  pophost                   -> j2mehost                  (host helpers: files, zip, identity)
  popapi                    -> gameapi                   (engine_api.h, the glue's interface)
  POP_                      -> GAME_                     (launcher identity, version, CMake options)
  "pop_gen.h"               -> "game_gen.h"              (the translator's header)

Game names such as pop_tt.exe or the pop_engine CMake target are left alone. Generated trees are
not touched; regenerate them. --check lists files that still contain old names.
"""
import re
import sys
from pathlib import Path

RULES = [
    # no leading \b: Java string literals hold "\nnamespace pop {"
    (re.compile(r"namespace pop\b"), "namespace j2me"),
    (re.compile(r"-DPOP_"), "-DGAME_"),   # CMake -D options
    (re.compile(r"\bpop::"), "j2me::"),
    (re.compile(r"\bpophost\b"), "j2mehost"),
    (re.compile(r"\bpopapi\b"), "gameapi"),
    (re.compile(r"\bPOP_"), "GAME_"),
    (re.compile(r'"pop_gen\.h"'), '"game_gen.h"'),
]
SUFFIXES = {".h", ".cpp", ".java", ".py", ".txt", ".bat", ".ps1", ".yml", ".rc", ".in", ".md", ".json"}
SKIP_PARTS = {"src", "decompiled", "gen", "extracted", "analysis", ".git", "build", "build-dist", "dist", "kit"}


def rename(text: str) -> str:
    for rx, new in RULES:
        text = rx.sub(new, text)
    return text


def files(args):
    for a in args:
        p = Path(a)
        if p.is_file():
            yield p
        else:
            for f in p.rglob("*"):
                rel = f.relative_to(p).parts
                if f.is_file() and f.suffix in SUFFIXES and not (set(rel[:-1]) & SKIP_PARTS):
                    yield f


def main() -> int:
    check = sys.argv[1:2] == ["--check"]
    args = sys.argv[2:] if check else sys.argv[1:]
    if not args:
        print(__doc__)
        return 2
    changed = 0
    for f in files(args):
        raw = f.read_bytes()
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError:
            continue
        new = rename(text)
        if new != text:
            changed += 1
            if check:
                print(f"old names: {f}")
            else:
                f.write_bytes(new.encode("utf-8"))
    print(f"{'files with old names' if check else 'renamed'}: {changed}")
    return 1 if check and changed else 0


if __name__ == "__main__":
    sys.exit(main())
