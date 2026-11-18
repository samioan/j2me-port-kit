"""Per-method opcode histograms: original class files vs the recompiled reference source.
usage: opdiff.py <repo> <id>   (uses <id>/analysis/names.merged.map for class and method names)"""
import re
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

repo, gid = Path(sys.argv[1]), sys.argv[2]
jdk = Path(r"C:/Program Files/Eclipse Adoptium/jdk-21.0.13.9-hotspot/bin")
KEEP = {"iadd", "isub", "imul", "idiv", "irem", "ishl", "ishr", "iushr", "iand", "ior", "ixor", "ineg",
        "ladd", "lsub", "lmul", "ldiv", "lshl", "lshr", "lushr", "land", "lor", "i2l", "l2i",
        "iaload", "baload", "saload", "caload", "aaload", "iastore", "bastore", "sastore", "castore", "aastore",
        "iinc", "putfield", "putstatic", "getfield", "getstatic", "invokevirtual", "invokestatic", "invokespecial",
        "tableswitch", "lookupswitch", "athrow", "arraylength", "newarray", "anewarray", "new", "checkcast", "instanceof"}
classes, methods = {}, {}
for line in (repo / gid / "analysis" / "names.merged.map").read_text(encoding="utf-8").splitlines():
    p = line.split()
    if len(p) == 3 and p[0] == "class":
        classes[p[1]] = p[2]
    if len(p) == 3 and p[0] == "method" and ")" in p[1]:
        owner, rest = p[1].split(".", 1)
        name, desc = rest[:rest.index("(")], rest[rest.index("("):]
        if desc.endswith(")") is False and not desc.endswith(")"):
            methods[(owner, name, desc)] = p[2]


def hist(cp, cls):
    out = subprocess.run([str(jdk / "javap"), "-c", "-p", "-s", "-cp", str(cp), cls], capture_output=True, text=True).stdout
    res, cur, pending = {}, None, None
    for line in out.splitlines():
        m = re.match(r"^  (?:[\w$.\[\]<>, ]+ )?([\w$<>]+)\((.*)\)(?: throws .*)?;$", line)
        if m:
            pending = m.group(1)
            continue
        m = re.match(r"^    descriptor: (\S+)$", line)
        if m and pending:
            cur = (pending, m.group(1))
            res[cur] = Counter()
            pending = None
            continue
        m = re.match(r"^\s+\d+: (\w+)", line)
        if m and cur and m.group(1) in KEEP:
            res[cur][m.group(1)] += 1
        if m and cur and m.group(1).startswith("if"):
            res[cur]["if*"] += 1
    return res


with tempfile.TemporaryDirectory() as t:
    cp = ";".join(str(j) for j in (repo / "tools" / "midp-stubs").glob("*.jar"))
    subprocess.run([str(jdk / "javac"), "-nowarn", "-proc:none", "--release", "8", "-cp", cp, "-d", t,
                    *map(str, (repo / gid / "src").glob("*.java"))], check=True, capture_output=True)
    for c in sorted((repo / gid / "extracted").glob("*.class")):
        old = c.stem
        new = classes.get(old, old)
        a, b = hist(repo / gid / "extracted", old), hist(Path(t), new)
        rename = lambda d: re.sub(r"L(\w+);", lambda m: "L" + classes.get(m.group(1), m.group(1)) + ";", d)
        bykey = {}
        for (n, d), h in b.items():
            bykey.setdefault(d, []).append((n, h))
        for (n, d), h in a.items():
            cands = [x for x in bykey.get(rename(d), [])]
            same = [x for x in cands if x[0] == n or x[0].startswith(n + "_") or x[0].startswith("m_")]
            if not same:
                continue
            best = min(same, key=lambda x: sum(((x[1] - h) + (h - x[1])).values()))
            diff = {k: (h[k], best[1][k]) for k in set(h) | set(best[1]) if h[k] != best[1][k]}
            # compiler idioms that legitimately differ
            for k in ("getstatic", "getfield", "invokevirtual", "invokespecial", "new", "checkcast", "iinc", "if*", "iadd", "isub", "arraylength"):
                diff.pop(k, None)
            if diff:
                print(f"{new}.{n}{d}: {diff}")
