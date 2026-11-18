"""Run the oracle on the recompiled reference source (renamed classes) and compare with the original
class files' trace. usage: ref_oracle.py <repo> <id> <seed> <ticks> <names spec>"""
import subprocess
import sys
import tempfile
from pathlib import Path

repo, gid, seed, ticks, names = Path(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5]
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from j2pk import config, javatools  # noqa: E402
from j2pk.compat import check_engine_ns  # noqa: E402

ce = check_engine_ns(config.load(repo.resolve()))
find_java = javatools.find_java

java = Path(find_java())
javac = java.with_name("javac.exe")
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    adapter, tool, raw, classes, data = t / "adapter", t / "tool", t / "raw", t / "classes", t / "data"
    for d in (adapter, tool, raw, classes, data):
        d.mkdir()
    subprocess.run([str(javac), "-nowarn", "-d", str(adapter), *map(str, (ce.CHECKS / "engine_adapter").rglob("*.java"))], check=True)
    subprocess.run([str(javac), "-nowarn", "-cp", str(adapter), "-d", str(tool), str(ce.CHECKS / "EngineOracle.java")], check=True)
    cp = ";".join(str(j) for j in ce.STUBS.glob("*.jar"))
    subprocess.run([str(javac), "-nowarn", "-proc:none", "--release", "8", "-cp", cp, "-d", str(raw),
                    *map(str, (Path(__import__("os").environ.get("SRC_ROOT", str(repo))) / gid / "src").glob("*.java"))], check=True, capture_output=True)
    for f in raw.rglob("*.class"):
        (classes / f.relative_to(raw)).parent.mkdir(parents=True, exist_ok=True)
        (classes / f.relative_to(raw)).write_bytes(ce.rewrite_system(f.read_bytes()))
    for f in ce.EXTRACTED.iterdir():
        if f.is_file() and f.suffix != ".class":
            (data / f.name).write_bytes(f.read_bytes())
    script = t / "s.txt"
    ce.write_script(script, ce.scenario(int(seed), int(ticks)))
    boot = ";".join([str(adapter), str(tool), str(classes)])
    props = [f"-D{k}={v}" for k, v in ce.SYS_PROPS.items()] + [f"-Doracle.names={names}", "-Ddbg=1"]
    out = repo / gid / "analysis" / f"engine-reference-{seed}.txt"
    subprocess.run([str(java), "-Djava.awt.headless=true", *props, f"-Xbootclasspath/a:{boot}", f"--patch-module=java.base={data}",
                    "EngineOracle", str(script), ticks, seed, str(out)], check=True)
    a = (repo / gid / "analysis" / f"engine-oracle-{seed}.txt").read_text().splitlines()
    b = out.read_text().splitlines()
    c = (repo / gid / "analysis" / f"engine-native-{seed}.txt").read_text().splitlines()
    first = lambda x, y: next((i for i, (p, q) in enumerate(zip(x, y)) if p != q), None)
    print("original vs reference source: first difference at", first(a, b))
    print("reference source vs native:   first difference at", first(b, c))
