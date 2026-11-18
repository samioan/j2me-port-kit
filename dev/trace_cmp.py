"""Method-entry traces of one tick: original class files vs recompiled reference source.
usage: trace_cmp.py <repo> <id> <seed> <ticks> <tick> <names spec>"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

repo, gid, seed, ticks, tick, names = Path(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6]
here = Path(__file__).resolve().parent
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from j2pk import config, javatools  # noqa: E402
from j2pk.compat import check_engine_ns  # noqa: E402

ce = check_engine_ns(config.load(repo.resolve()))
find_java = javatools.find_java

java = Path(find_java())
javac = java.with_name("javac.exe")
cmap = dict(kv.split("=") for kv in names.split(","))           # original -> renamed
rmap = {v: k for k, v in cmap.items()}
mrev = {}
for line in (repo / gid / "analysis" / "names.merged.map").read_text(encoding="utf-8").splitlines():
    p = line.split()
    if len(p) == 3 and p[0] == "method":
        owner, rest = p[1].split(".", 1)
        mrev[(cmap.get(owner, owner), p[2])] = rest[:rest.index("(")]
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    adapter, tool, raw, ref, orig, data, tt = (t / x for x in ("adapter", "tool", "raw", "ref", "orig", "data", "tt"))
    for d in (adapter, tool, raw, ref, orig, data, tt):
        d.mkdir()
    subprocess.run([str(javac), "-nowarn", "-d", str(adapter), *map(str, (ce.CHECKS / "engine_adapter").rglob("*.java"))], check=True)
    subprocess.run([str(javac), "-nowarn", "-cp", str(adapter), "-d", str(tool), str(ce.CHECKS / "EngineOracle.java")], check=True)
    subprocess.run([str(javac), "-nowarn", "-d", str(tt), str(here / "TickTrace.java")], check=True)
    cp = ";".join(str(j) for j in ce.STUBS.glob("*.jar"))
    subprocess.run([str(javac), "-nowarn", "-proc:none", "--release", "8", "-g", "-cp", cp, "-d", str(raw),
                    *map(str, (repo / gid / "src").glob("*.java"))], check=True, capture_output=True)
    for f in raw.rglob("*.class"):
        (ref / f.name).write_bytes(ce.rewrite_system(f.read_bytes()))
    for f in ce.EXTRACTED.iterdir():
        if f.is_file() and f.suffix == ".class":
            (orig / f.name).write_bytes(ce.rewrite_system(f.read_bytes()))
        elif f.is_file():
            (data / f.name).write_bytes(f.read_bytes())
    script = t / "s.txt"
    ce.write_script(script, ce.scenario(int(seed), int(ticks)))
    results = {}
    for label, classes, spec in (("orig", orig, ""), ("ref", ref, names)):
        boot = ";".join([str(adapter), str(tool), str(classes)])
        props = [f"-D{k}={v.replace(chr(32), chr(95))}" for k, v in ce.SYS_PROPS.items()] + [f"-Doracle.names={spec}"]
        out = t / f"{label}.trace"
        filters = ",".join((cmap.values() if label == "ref" else cmap.keys()))
        r = subprocess.run([str(java), "-cp", str(tt), "TickTrace", tick, str(out), filters, "--", "-Djava.awt.headless=true", *props,
                        f"-Xbootclasspath/a:{boot}", f"--patch-module=java.base={data}", "EngineOracle", str(script), ticks, seed,
                        str(t / f"{label}.txt")], check=False, capture_output=True, text=True, timeout=1800)
        print(label, "tracer:", r.returncode, r.stdout[-600:], r.stderr[-1500:])
        lines = out.read_text().splitlines() if out.exists() else []
        if label == "ref":
            norm = []
            for l in lines:
                cls, rest = l.split(".", 1)
                name, desc = rest[:rest.index("(")], rest[rest.index("("):]
                o = rmap.get(cls, cls)
                for k, v in cmap.items():
                    desc = desc.replace(f"L{v};", f"L{k};")
                norm.append(f"{o}.{mrev.get((cls, name), name)}{desc}")
            lines = norm
        results[label] = lines
    a, b = results["orig"], results["ref"]
    print("calls:", len(a), "original,", len(b), "reference")
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            print("first different call at", i)
            for k in range(max(0, i - 12), min(len(a), i + 6)):
                print(f"  {k:6} {a[k]:45} | {b[k] if k < len(b) else ''}")
            break
    else:
        print("identical call sequences")
