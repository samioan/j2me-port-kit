"""Suggest WIDEN entries: for methods whose recompiled narrowing casts outnumber the original's,
greedily widen byte/short/char locals until the counts match (recompiling the class each time).

usage: auto_widen.py <repo> <id>    (run after build_reference.py)
Prints ("File.java", "<method line>", "<decl>") tuples; methods it cannot settle are reported.
"""
import re
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

repo, gid = Path(sys.argv[1]), sys.argv[2]
sys.path.insert(0, str(repo / "tools"))
import check_narrowing as cn  # noqa: E402

jdk = Path(r"C:/Program Files/Eclipse Adoptium/jdk-21.0.13.9-hotspot/bin")
javac, javap = jdk / "javac.exe", jdk / "javap.exe"
src = repo / gid / "src"
cp = ";".join(str(j) for j in (repo / "tools" / "midp-stubs").glob("*.jar"))
OPS = ("i2b", "i2s", "i2c")
JTYPE = {"I": "int", "Z": "boolean", "B": "byte", "C": "char", "S": "short", "J": "long", "F": "float", "D": "double"}


def java_params(desc):
    out, i = [], 1
    while desc[i] != ")":
        dims = 0
        while desc[i] == "[":
            dims += 1
            i += 1
        if desc[i] == "L":
            end = desc.index(";", i)
            t = desc[i + 1:end].rsplit("/", 1)[-1]
            i = end + 1
        else:
            t = JTYPE[desc[i]]
            i += 1
        out.append(t + "[]" * dims)
    return out


def compile_counts(texts, cls):
    with tempfile.TemporaryDirectory() as t:
        d = Path(t)
        for name, text in texts.items():
            (d / name).write_text(text, encoding="utf-8")
        r = subprocess.run([str(javac), "-nowarn", "-proc:none", "--release", "8", "-cp", cp, "-d", str(d / "out"),
                            *map(str, d.glob("*.java"))], capture_output=True, text=True)
        if r.returncode:
            return None
        return cn.methods(javap, d / "out", cls)[0]


def method_span(text, name, params):
    pat = re.compile(r"^   [\w\s\[\]]*?\b" + re.escape(name) + r"\((.*)\) (?:throws [\w, ]+ )?\{$", re.M)
    for m in pat.finditer(text):
        got = [p.strip().rsplit(" ", 1)[0] for p in m.group(1).split(",")] if m.group(1).strip() else []
        if got == params:
            end = text.index("\n   }\n", m.end())
            return m.start(), end, m.group(0)
    return None


texts = {p.name: p.read_text(encoding="utf-8") for p in src.glob("*.java")}
# Which class/method pairs are flagged: run the checker's own comparison
out = subprocess.run([sys.executable, str(repo / "tools" / "check_narrowing.py")], capture_output=True, text=True).stdout
flagged = re.findall(r"^(\w+)\.([\w$]+)(\([^)]*\)\S*): original (\{[^}]*\}) rebuilt (\{[^}]*\})", out, re.M)
entries, unsolved = [], []
renames = {}
merged = repo / gid / "analysis" / "names.merged.map"
for line in merged.read_text(encoding="utf-8").splitlines():
    parts = line.split()
    if len(parts) == 3 and parts[0] == "class":
        renames[parts[1]] = parts[2]
mrenames = {}
for line in merged.read_text(encoding="utf-8").splitlines():
    parts = line.split()
    if len(parts) == 3 and parts[0] == "method":
        owner, rest = parts[1].split(".", 1)
        mrenames[(renames.get(owner, owner), rest)] = parts[2]
for cls, name, desc, orig, rebuilt in flagged:
    orig, rebuilt = eval(orig), eval(rebuilt)
    if all(rebuilt.get(k, 0) <= orig.get(k, 0) for k in OPS) and rebuilt != orig:
        unsolved.append(f"{cls}.{name}{desc}: rebuilt has FEWER casts {orig} vs {rebuilt}")
        continue
    jcls = renames.get(cls, cls)
    fname = f"{jcls}.java"
    if (jcls, name + desc) in mrenames:
        name = mrenames[(jcls, name + desc)]
    elif (cls, name + desc) in mrenames:
        name = mrenames[(cls, name + desc)]
    params = [renames.get(p, p) for p in java_params(desc)]
    span = method_span(texts[fname], name, params)
    if span is None:
        unsolved.append(f"{cls}.{name}{desc}: method not found in {fname} (renamed?)")
        continue
    start, end, head = span
    body = texts[fname][start:end]
    cands = list(dict.fromkeys(re.findall(r"\b((?:byte|short|char) var\d+)\b", body)))
    chosen = []
    target = Counter({k: orig.get(k, 0) for k in OPS})

    def counts_with(decls):
        b = body
        for decl in decls:
            b = re.sub(r"\b" + re.escape(decl) + r"\b", "int " + decl.split()[1], b)
        t2 = dict(texts)
        t2[fname] = texts[fname][:start] + b + texts[fname][end:]
        res = compile_counts(t2, jcls)
        if res is None:
            return None
        key = next((k for k in res if k[1] == desc.replace("L" + cls + ";", "L" + jcls + ";") or k[0] == name and len(res[k]) >= 0), None)
        for k in res:
            if k[1] == cn_desc and k[0] == name:
                return Counter({o: res[k][o] for o in OPS})
        return None

    cn_desc = desc
    for o, n in renames.items():
        cn_desc = cn_desc.replace(f"L{o};", f"L{n};")
    current = counts_with([])
    for decl in cands:
        if current == target:
            break
        trial = counts_with(chosen + [decl])
        if trial is None:
            continue
        if all(trial[k] >= target[k] for k in OPS) and sum(trial.values()) < sum(current.values()):
            chosen.append(decl)
            current = trial
    if current == target:
        for decl in chosen:
            entries.append((fname, head, decl))
    else:
        unsolved.append(f"{cls}.{name}{desc}: best {dict(current)} target {dict(target)} with {chosen}")
for e in entries:
    print(f'    ("{e[0]}", "{e[1]}", "{e[2]}"),')
for u in unsolved:
    print("# UNSOLVED", u)
