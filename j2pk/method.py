"""j2pk method Class.name [--bytecode] | Class:LINE: one method of the renamed source (<id>/src).

Prints the method (every overload of that name) with line numbers, marking lines that have errors
in the last compile check. Class:LINE prints the method containing that line. --bytecode also
prints the original method's bytecode (javap of the JAR's class, found through
<id>/analysis/names.merged.map), to compare with the decompiled source.
(Replaces dev/showm.py.)
"""
import argparse
import re
import subprocess

from . import javatools
from .errors import parse
from .outline import methods


def source_file(port, cls):
    hits = sorted(port.src.rglob(f"{cls}.java"))
    if not hits:
        raise SystemExit(f"no {cls}.java in {port.src} (run j2pk reference)")
    return hits[0]


def originals(port, cls, name):
    """(original class, [(original method name, descriptor or None)]) through names.merged.map."""
    path = port.analysis / "names.merged.map"
    classes, meths = {}, []
    lines = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
    for line in lines:
        p = line.split()
        if len(p) == 3 and p[0] == "class":
            classes[p[2]] = p[1]
    orig_cls = classes.get(cls, cls)
    renamed_away = set()
    for line in lines:
        p = line.split()
        if len(p) == 3 and p[0] == "method" and p[1].startswith(orig_cls + "."):
            m = re.match(r"(\w+|<init>)(\(.*)", p[1][len(orig_cls) + 1:])
            if not m:
                continue
            if p[2] == name:
                meths.append((m.group(1), m.group(2)))
            renamed_away.add(m.group(1))
    if not meths and name not in renamed_away:
        meths.append((orig_cls if name == cls else name, None))
    return orig_cls, sorted(set(meths))


def javap_blocks(port, orig_cls):
    """[(header, descriptor, [lines])] for every member of the original class."""
    qual = f"{port.package}.{orig_cls}" if port.package else orig_cls
    out = subprocess.run([str(javatools.jdk_tool("javap")), "-c", "-p", "-s", "-classpath", str(port.extracted), qual],
                         capture_output=True, text=True).stdout
    blocks = []
    for line in out.splitlines():
        if line.startswith("  ") and not line.startswith("    ") and line.strip():
            blocks.append([line.strip(), None, [line]])
        elif blocks:
            blocks[-1][2].append(line)
            if line.strip().startswith("descriptor:") and blocks[-1][1] is None:
                blocks[-1][1] = line.split(":", 1)[1].strip()
    return blocks


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk method")
    ap.add_argument("target", help="Class.name or Class:LINE (renamed names, as in <id>/src)")
    ap.add_argument("--bytecode", action="store_true")
    a = ap.parse_args(argv)
    m = re.fullmatch(r"([\w$]+)[.:](\w+|<init>)", a.target)
    if not m:
        raise SystemExit("usage: j2pk method Class.name | Class:LINE [--bytecode]")
    cls, what = m.group(1), m.group(2)
    path = source_file(port, cls)
    lines = path.read_text(encoding="utf-8").splitlines()
    ms = methods(lines)
    if ":" in a.target and what.isdigit():
        sel = [x for x in ms if x[0] <= int(what) <= x[1]]
    else:
        sel = [x for x in ms if x[2] == what]
    if not sel:
        raise SystemExit(f"no method {what!r} in {path.name}" + (" (try Class:LINE)" if not what.isdigit() else ""))
    errs = {}
    for f, n, msg in parse(port) or []:
        if f.name == path.name:
            errs.setdefault(n, []).append(msg)
    for s, e, name, sig in sel:
        print(f"{path.name}:{s}-{e}  {sig}")
        for i in range(s, e + 1):
            mark = "   <<< " + "; ".join(errs[i]) if i in errs else ""
            print(f"{i:6d} {lines[i - 1]}{mark}")
    if a.bytecode:
        names = sorted({x[2] for x in sel})
        for name in names:
            orig_cls, origs = originals(port, cls, name)
            blocks = javap_blocks(port, orig_cls)
            for oname, desc in origs:
                for header, d, body in blocks:
                    hn = re.search(r"([\w$<>]+)\(", header)
                    hname = hn.group(1).rsplit(".", 1)[-1] if hn else ""
                    if hname == oname and (desc is None or d == desc):
                        print(f"\n--- bytecode: {orig_cls}.{oname}{d or ''} (original) ---")
                        print("\n".join(body).rstrip())
    return 0
