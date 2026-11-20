#!/usr/bin/env python3
"""Outline a renamed source file: every method with its line range and size, plus
approximate name-based callers/callees (overloads are not resolved). Aids the phase 1 read-through of Game.

    j2pk outline Game                 # all methods, in file order
    j2pk outline Game --big 150       # only methods of >= 150 lines
    j2pk outline Game --calls 4       # callers/callees of the method (name or first line)
"""
import re
import sys
from pathlib import Path

SIG = re.compile(r"^( {3,4})(?:(?:public|private|protected|static|final|synchronized|abstract)\s+)*"
                 r"([\w\[\]<>]+)\s+(\w+)\((.*?)\)\s*(?:throws [\w, ]+)?\s*\{\s*$")
CTOR = re.compile(r"^( {3,4})(?:(?:public|private|protected)\s+)?(\w+)\((.*?)\)\s*(?:throws [\w, ]+)?\s*\{\s*$")


def methods(lines):
    """[(start_line, end_line, name, signature)]: members at the decompiler's member indent
    (Vineflower 3 spaces, Sporeflower 4), closed by "}" at the same indent."""
    out, cur = [], None
    for i, line in enumerate(lines, 1):
        m = SIG.match(line)
        c = CTOR.match(line)
        if (m or c) and cur is None:
            name = m.group(3) if m else c.group(2)
            params = m.group(4) if m else c.group(3)
            cur = (i, name, f"{m.group(2) + ' ' if m else ''}{name}({params})", (m or c).group(1) + "}")
        elif cur is not None and line == cur[3]:
            out.append((cur[0], i, cur[1], cur[2]))
            cur = None
    return out


def main(port, argv) -> int:
    sys_argv = ["outline", *argv]
    if len(sys_argv) < 2:
        print(__doc__)
        return 2
    lines = (port.src / f"{sys_argv[1]}.java").read_text(encoding="utf-8").splitlines()
    ms = methods(lines)
    big = int(sys_argv[sys_argv.index("--big") + 1]) if "--big" in sys_argv else 0
    if "--calls" in sys_argv:
        target = sys_argv[sys_argv.index("--calls") + 1]
        sel = [m for m in ms if str(m[0]) == target or m[2] == target]
        names = {m[2] for m in ms}
        for s, e, n, sig in sel:
            body = "\n".join(lines[s:e])
            callees = sorted({c for c in re.findall(r"\b(\w+)\(", body) if c in names and c != n})
            callers = sorted({f"{n2}@{s2}" for s2, e2, n2, _ in ms
                              if re.search(rf"\b{n}\(", "\n".join(lines[s2:e2])) and n2 != n})
            print(f"{s}-{e} {sig}\n  calls:     {', '.join(callees)}\n  called by: {', '.join(callers)}")
        return
    for s, e, n, sig in ms:
        if e - s + 1 >= big:
            print(f"{s:5d}-{e:<5d} {e - s + 1:5d}  {sig}")
    print(f"\n{len(ms)} methods")


if __name__ == "__main__":
    main()
