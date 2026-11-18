"""j2pk errors [--lines] [--top N]: the last compile check's javac errors grouped by method.

Reads <id>/analysis/logs/compile-errors.txt (written by `j2pk reference` when the compile check
fails, removed when it passes). Default: the methods with the most errors first, top 20, with a
count. --lines: one line per error with its source line instead. Then `j2pk method Class.name`.
(Replaces dev/errmeth.py and dev/errlines.py.)
"""
import argparse
import re
from collections import OrderedDict
from pathlib import Path

from .outline import methods

ERR = re.compile(r"(.*?\.java):(\d+): error: (.*)")


def parse(port):
    """[(file Path, line, message)] from the last failed compile check, or None if it passed."""
    log = port.analysis / "logs" / "compile-errors.txt"
    if not log.exists():
        return None
    out = []
    for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
        m = ERR.match(line.strip())
        if m:
            out.append((Path(m.group(1)), int(m.group(2)), m.group(3)))
    return out


def enclosing(cache, path, line):
    """(Class, method name, start line) of the method containing a line, or (Class, '<field>', 0)."""
    if path not in cache:
        try:
            lines = path.read_text(encoding="utf-8").splitlines()
        except OSError:
            lines = []
        cache[path] = (lines, methods(lines))
    lines, ms = cache[path]
    for s, e, name, _sig in ms:
        if s <= line <= e:
            return path.stem, name, s
    return path.stem, "<outside a method>", 0


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk errors")
    ap.add_argument("--lines", action="store_true")
    ap.add_argument("--top", type=int, default=20)
    a = ap.parse_args(argv)
    errs = parse(port)
    if errs is None:
        print("no compile errors (the last compile check passed, or j2pk reference has not run)")
        return 0
    cache = {}
    if a.lines:
        for path, n, msg in errs:
            cls, name, _ = enclosing(cache, path, n)
            src = cache[path][0][n - 1].strip() if n <= len(cache[path][0]) else ""
            print(f"{path.name}:{n} [{cls}.{name}] {msg[:80]}\n      {src[:150]}")
        print(f"{len(errs)} error(s)")
        return 1
    groups = OrderedDict()
    for path, n, msg in errs:
        key = enclosing(cache, path, n)
        groups.setdefault(key, []).append((n, msg))
    ranked = sorted(groups.items(), key=lambda kv: -len(kv[1]))
    for (cls, name, start), items in ranked[:a.top]:
        print(f"{len(items):4d}  {cls}.{name}  (line {start}; first: {items[0][1][:70]})")
    more = f", top {a.top} shown" if len(ranked) > a.top else ""
    print(f"{len(errs)} error(s) in {len(groups)} method(s){more}. Next: j2pk method Class.name")
    return 1
