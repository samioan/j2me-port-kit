"""Whole-engine equivalence check: the original class files vs the translated C++ engine.

    j2pk oracle                              the Release checker, the game's default scenarios
    j2pk oracle --ticks 6000 --seeds 1 2 3   custom fuzz
    j2pk oracle --exe <other checker>        e.g. a Debug build
    j2pk oracle --script FILE                one key script instead of the generated ones

Both sides run the game's own thread under the same cooperative schedule and game clock (the glue's
fiber scheduler and oracle/OracleThread.java), with the same scripted events and java.util.Random
seed, and print a fingerprint of every static field of the game's classes, the canvas and every
game object held in static fields after each tick. Any divergence fails with the first differing
tick and fields. The checker runs at the original width with the original menus, where every
desktop patch must return the original value, so the shipped engine itself is what gets compared.

The game repo provides port.json's "oracle" block (the classes, MIDlet, canvas, state field, input
and thread model; see kit/oracle/EngineOracle.java) and tools/scenarios.py: SYS_PROPS (the oracle's
system properties) and scenario(seed, ticks) -> [(tick, op, arg)], built with j2pk.script. Optional
DEFAULT_TICKS and DEFAULT_SEEDS. Optional tools/oracle/: OracleHooks.java (per-game code) and
adapter/ (files that replace the kit's adapter files of the same path). The original classes' java/lang/System, Thread and java/util/Random references are
rewritten to the oracle's (constant pool only). Traces go to <id>/analysis/.
"""
import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from . import javatools
from .config import KIT, game_module
from .script import write_script


REWRITE = {b"java/lang/System": b"oracle/OracleSyst", b"java/lang/Thread": b"oracle/OracleThread",
           b"Ljava/lang/Thread;": b"Loracle/OracleThread;", b"java/util/Random": b"oracle/OracleRandom",
           b"Ljava/util/Random;": b"Loracle/OracleRandom;"}


def rewrite_system(data: bytes) -> bytes:
    """Rewrites the Utf8 constants naming java.lang.System and java.lang.Thread in a class file."""
    out = bytearray(data[:10])
    count = struct.unpack(">H", data[8:10])[0]
    pos, i = 10, 1
    while i < count:
        tag = data[pos]
        if tag == 1:
            n = struct.unpack(">H", data[pos + 1:pos + 3])[0]
            s = data[pos + 3:pos + 3 + n]
            if s in REWRITE:
                r = REWRITE[s]
                out += bytes([1]) + struct.pack(">H", len(r)) + r
            else:
                out += data[pos:pos + 3 + n]
            pos += 3 + n
        else:
            size = {3: 5, 4: 5, 5: 9, 6: 9, 7: 3, 8: 3, 9: 5, 10: 5, 11: 5, 12: 5, 15: 4, 16: 3, 17: 5, 18: 5, 19: 3, 20: 3}[tag]
            out += data[pos:pos + size]
            pos += size
            if tag in (5, 6):
                i += 1
        i += 1
    return bytes(out + data[pos:])


def oracle_props(block: dict) -> dict:
    """port.json's oracle block as EngineOracle's -Doracle.* properties."""
    out = {}
    for key, value in block.items():
        if isinstance(value, list):
            value = "|".join(value) if key == "state" else ",".join(value)
        elif isinstance(value, bool):
            value = "true" if value else "false"
        out[f"oracle.{key}"] = str(value)
    return out


def adapter_sources(port) -> list[str]:
    """The kit's MIDP adapter, with any same-path file from the game's tools/oracle/adapter instead."""
    kit, game = KIT / "oracle" / "adapter", port.tools / "oracle" / "adapter"
    files = {p.relative_to(kit): p for p in kit.rglob("*.java")}
    if game.is_dir():
        files.update({p.relative_to(game): p for p in game.rglob("*.java")})
    return [str(files[k]) for k in sorted(files)]


def compile_oracle(port, adapter: Path, tool: Path) -> None:
    """Compiles the adapter into `adapter` and EngineOracle plus the game's hooks into `tool`."""
    javac = javatools.jdk_tool("javac")
    subprocess.run([str(javac), "-nowarn", "-d", str(adapter), *adapter_sources(port)], check=True)
    tool_sources = [KIT / "oracle" / "EngineOracle.java", *sorted((port.tools / "oracle").glob("*.java"))]
    subprocess.run([str(javac), "-nowarn", "-cp", str(adapter), "-d", str(tool), *map(str, tool_sources)], check=True)


def main(port, argv) -> int:
    sc = game_module(port, "scenarios")
    if sc is None:
        sys.exit("tools/scenarios.py is missing (SYS_PROPS and scenario(seed, ticks))")
    SYS_PROPS = sc.SYS_PROPS
    EXTRACTED, STUBS_CP, ANALYSIS = port.extracted, javatools.classpath(port.stubs), port.analysis
    if not port.oracle.get("classes"):
        sys.exit('port.json: the "oracle" block needs at least classes, midlet and canvas')
    ap = argparse.ArgumentParser(prog="j2pk oracle")
    ap.add_argument("--exe", type=Path, default=port.checker, help="headless driver to test (default: the Release checker)")
    ap.add_argument("--ticks", type=int, default=getattr(sc, "DEFAULT_TICKS", 2500))
    ap.add_argument("--seeds", type=int, nargs="*", default=getattr(sc, "DEFAULT_SEEDS", [1, 2, 3, 4, 5, 6]))
    ap.add_argument("--script", type=Path, help="use this key script instead of generated fuzz")
    args = ap.parse_args(argv)

    java = Path(javatools.find_java())
    sep = ";" if sys.platform == "win32" else ":"
    ANALYSIS.mkdir(exist_ok=True)
    total = 0
    with tempfile.TemporaryDirectory(prefix="pop_oracle_") as tmp:
        tmp = Path(tmp)
        adapter, tool, classes, data = tmp / "adapter", tmp / "tool", tmp / "classes", tmp / "data"
        for d in (adapter, tool, classes, data):
            d.mkdir()
        compile_oracle(port, adapter, tool)
        for f in EXTRACTED.rglob("*"):
            if f.is_file() and f.suffix == ".class":
                dest = classes / f.relative_to(EXTRACTED)
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(rewrite_system(f.read_bytes()))
            elif f.is_file() and "META-INF" not in f.parts:
                (data / f.name).write_bytes(f.read_bytes())
        fonts = tmp / "fonts.txt"
        subprocess.run([str(args.exe), "--data", str(EXTRACTED), "--ticks", "0", "--font-metrics", str(fonts), "--quiet"], check=True)
        # adapter first, so its API classes are found before nothing else; the game loads resources
        # through Class.getResourceAsStream on bootstrap classes, i.e. as java.base resources
        boot = sep.join([str(adapter), str(tool), str(classes)])
        props = [f"-D{k}={v}" for k, v in {**oracle_props(port.oracle), **SYS_PROPS}.items()] + [f"-Doracle.fonts={fonts}"]
        for seed in args.seeds:
            script = tmp / f"script{seed}.txt"
            if args.script:
                script = args.script
            else:
                write_script(script, sc.scenario(seed, args.ticks))
            java_trace, cpp_trace = ANALYSIS / f"engine-oracle-{seed}.txt", ANALYSIS / f"engine-native-{seed}.txt"

            def run_java(extra=()):
                cmd = [str(java), "-Djava.awt.headless=true", *props, f"-Xbootclasspath/a:{boot}",
                       f"--patch-module=java.base={data}", "EngineOracle", str(script), str(args.ticks), str(seed),
                       str(java_trace), *extra]
                subprocess.run(cmd, check=True)

            def run_cpp(extra=()):
                cmd = [str(args.exe), "--data", str(EXTRACTED), "--ticks", str(args.ticks), "--seed", str(seed),
                       "--script", str(script), "--trace", str(cpp_trace), "--quiet", *extra]
                subprocess.run(cmd, check=True)

            run_java()
            run_cpp()
            a, b = java_trace.read_text().splitlines(), cpp_trace.read_text().splitlines()
            states = sorted({int(line.split()[2]) for line in a})
            for i, (x, y) in enumerate(zip(a, b)):
                if x != y:
                    dj, dc = ANALYSIS / "engine-oracle-dump.txt", ANALYSIS / "engine-native-dump.txt"
                    run_java((str(i), str(dj)))
                    run_cpp(("--dump", str(i), str(dc)))
                    jl, cl = dj.read_text().splitlines(), dc.read_text().splitlines()
                    print(f"seed {seed}: first divergence at tick {i}: oracle '{x}' native '{y}'")
                    shown = 0
                    for n, (p, q) in enumerate(zip(jl, cl)):
                        if p.split("=", 1)[-1] != q.split("=", 1)[-1]:
                            pv, qv = p.split(" [", 1), q.split(" [", 1)
                            detail = ""
                            if len(pv) == 2 and len(qv) == 2:
                                pe, qe = pv[1].rstrip("]").split(","), qv[1].rstrip("]").split(",")
                                cells = [f"[{k}] {u} vs {v}" for k, (u, v) in enumerate(zip(pe, qe)) if u != v][:12]
                                detail = "  cells (oracle vs native): " + "; ".join(cells)
                            print(f"  field #{n}: oracle {pv[0]}   native {qv[0]}{detail}")
                            shown += 1
                            if shown >= 25:
                                break
                    if len(jl) != len(cl):
                        print(f"  field counts differ: oracle {len(jl)} native {len(cl)}")
                    return 1
            if len(a) != len(b):
                print(f"seed {seed}: trace lengths differ: oracle {len(a)} native {len(b)}")
                return 1
            total += len(a)
            print(f"seed {seed}: {len(a)} ticks identical (states visited: {states})", flush=True)
    print(f"engine equivalence: {total} ticks, {len(args.seeds)} scenario(s), all state fingerprints identical")
    return 0


