"""Whole-engine equivalence check: the original class files vs the translated C++ engine.

    j2pk oracle                              the Release checker, the game's default scenarios
    j2pk oracle --ticks 6000 --seeds 1 2 3   custom fuzz
    j2pk oracle --exe <other checker>        e.g. a Debug build
    j2pk oracle --script FILE                one key script instead of the generated ones
    j2pk oracle --smoke                      seed 1 for 500 ticks: the inner loop (~2 s)

Seeds run in parallel: every seed's JVM run and native run are separate processes started together
(--jobs N caps them); the results print in seed order, and a divergence is analysed for the lowest
failing seed. The oracle's own classes are compiled once per version into the tool cache.
J2PK_JVM_OPTS adds JVM options (e.g. -XX:TieredStopAtLevel=1: a little faster with many seeds on
few cores, slower for one).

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
import os
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from . import javatools
from .config import KIT, game_module
from .script import write_script


SMOKE_SEED, SMOKE_TICKS = 1, 500  # j2pk oracle --smoke (scenarios.py may set SMOKE_TICKS)

REWRITE = {b"java/lang/System": b"oracle/OracleSyst", b"java/lang/Thread": b"oracle/OracleThread",
           b"Ljava/lang/Thread;": b"Loracle/OracleThread;", b"java/util/Random": b"oracle/OracleRandom",
           b"Ljava/util/Random;": b"Loracle/OracleRandom;", b"java/util/Timer": b"oracle/OracleTimer",
           b"Ljava/util/Timer;": b"Loracle/OracleTimer;", b"java/util/TimerTask": b"oracle/OracleTimerTask",
           b"Ljava/util/TimerTask;": b"Loracle/OracleTimerTask;", b"java/lang/Runtime": b"oracle/OracleRuntime",
           b"Ljava/lang/Runtime;": b"Loracle/OracleRuntime;"}
# inside method descriptors too (Timer.schedule(TimerTask, long, long)): only these, so the Thread and
# Random rewrites stay exactly as they were
DESC_REWRITE = {b"Ljava/util/TimerTask;": b"Loracle/OracleTimerTask;", b"Ljava/util/Timer;": b"Loracle/OracleTimer;",
                b"Ljava/lang/Runtime;": b"Loracle/OracleRuntime;"}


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
            r = REWRITE.get(s)
            if r is None and s.startswith(b"(") and any(k in s for k in DESC_REWRITE):
                r = s
                for k, v in DESC_REWRITE.items():
                    r = r.replace(k, v)
            if r is not None:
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


# new String(byte[]) and getBytes() without an encoding: ISO-8859-1, as the native runtime (jrt.cpp
# String) and the handsets; the JVM's default is UTF-8 since JDK 18
JVM_CHARSET = ["-Dfile.encoding=ISO-8859-1"]

SPIN_SRC = KIT / "java" / "SpinYield.java"


def copy_manifest(extracted: Path, data: Path) -> None:
    """The JAR's /META-INF/MANIFEST.MF as a resource: a game may read its own manifest (Postal Babes
    looks its properties up there), and the phone and the native host (the data folder) serve it."""
    manifest = extracted / "META-INF" / "MANIFEST.MF"
    if manifest.is_file():
        (data / "META-INF").mkdir(exist_ok=True)
        (data / "META-INF" / "MANIFEST.MF").write_bytes(manifest.read_bytes())


def spin_yield(java: Path, tool: Path, classes: Path, log: Path) -> None:
    """Busy waits in the original class files yield each iteration, as J2Cpp translates them
    (kit/java/SpinYield.java, J2Cpp.spinWait). The changed loops are listed in `log`."""
    sep = ";" if sys.platform == "win32" else ":"
    cp = sep.join([*(str(j) for j in javatools.asm()), str(tool)])
    out = subprocess.run([str(java), "-cp", cp, "SpinYield", str(classes), "oracle/OracleThread"],
                         check=True, capture_output=True, text=True).stdout
    log.parent.mkdir(parents=True, exist_ok=True)
    log.write_text(out, encoding="utf-8")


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
    # the busy-wait pass over the class files (needs ASM, not the adapter)
    asm = (";" if sys.platform == "win32" else ":").join(str(j) for j in javatools.asm())
    subprocess.run([str(javac), "-nowarn", "-cp", asm, "-d", str(tool), str(SPIN_SRC)], check=True)


def checker_pointer(port) -> list[str]:
    """The checker's --pointer for port.json oracle.pointer (it maps P/D/R the way the oracle does)."""
    mode = port.oracle.get("pointer", "")
    # "rotated": the glue turns landscape touches into the portrait screen's (sched Config.rotated)
    return ["--pointer", mode] if mode and mode != "rotated" else []


MEDIA = {".png", ".jpg", ".gif", ".bmp", ".wav", ".mid", ".midi", ".amr", ".mp3", ".mmf", ".ott", ".aac"}


def font_metrics(exe: Path, extracted: Path, fonts: Path, tmp: Path) -> None:
    """The checker's font metrics for the oracle's Font (--font-metrics), with the widths of the
    characters past the first 256 the JAR may show (--font-chars). A checker built before
    --font-chars rejects it; it then gives the first 256 only, as before."""
    base = [str(exe), "--data", str(extracted), "--ticks", "0", "--font-metrics", str(fonts), "--quiet"]
    extra = font_chars(extracted, tmp / "font_chars.txt")
    if extra and subprocess.run(base + extra, capture_output=True).returncode == 0:
        return
    subprocess.run(base, check=True)


def font_chars(extracted: Path, out: Path) -> list:
    """The checker's --font-chars arguments: [] when the JAR has no character past the first 256
    (a checker built before the option then still works)."""
    chars = font_char_set(extracted)
    if not chars:
        return []
    out.write_text(" ".join(str(c) for c in sorted(chars)), encoding="ascii")
    return ["--font-chars", str(out)]


def font_char_set(extracted: Path) -> set:
    """The characters past the first 256 the game may draw, for the checker's --font-chars: the UTF-8
    sequences in every file but images and sounds (text is often length-prefixed UTF-8 inside a
    binary file, Devil May Cry 4's .sce scenes; the class files' string constants decode alike), a
    superset with some noise from binary data. The oracle's Font has widths for these; any other
    character measures like '?' there."""
    chars = set()
    for f in extracted.rglob("*"):
        if not f.is_file() or "META-INF" in f.parts or f.suffix.lower() in MEDIA:
            continue
        text = f.read_bytes().decode("utf-8", "ignore")
        chars.update(ord(c) for c in text if 256 <= ord(c) < 0x10000 and not 0xD800 <= ord(c) < 0xE000)
    return chars


def flatten(port, java: Path, classes: Path, tmp: Path) -> None:
    """A JAR whose classes span several packages: move them into the default package with the names
    `j2pk reference` gave them (reference.flat_names; PrepareClasses --map, a pure ASM remap), so
    port.json's class names find them. Nothing else in the class files changes."""
    from .reference import PREPARE_SRC, flat_names
    if not port.flatten_packages:
        return
    moves = flat_names(c.relative_to(classes).with_suffix("").as_posix() for c in classes.rglob("*.class"))
    if not moves:
        return
    sep = ";" if sys.platform == "win32" else ":"
    cp = sep.join(str(j) for j in javatools.asm())
    prep = tmp / "prepare"
    prep.mkdir()
    subprocess.run([str(javatools.jdk_tool("javac")), "-nowarn", "-d", str(prep), "-cp", cp, str(PREPARE_SRC)], check=True)
    (tmp / "moves.txt").write_text("".join(f"{a} {b}\n" for a, b in sorted(moves.items())), encoding="utf-8")
    subprocess.run([str(java), "-cp", f"{cp}{sep}{prep}", "PrepareClasses", str(classes), str(classes),
                    str(tmp / "flatten.txt"), "--map", str(tmp / "moves.txt")], check=True, stdout=subprocess.DEVNULL)


def compiled_oracle(port) -> tuple[Path, Path]:
    """(adapter, tool) class folders, compiled once per version of their sources (javac twice costs
    about two seconds), in the tool cache."""
    import hashlib
    import shutil
    sources = [Path(p) for p in adapter_sources(port)] + [KIT / "oracle" / "EngineOracle.java", SPIN_SRC,
                                                         *sorted((port.tools / "oracle").glob("*.java"))]
    h = hashlib.sha256()
    for p in sources:
        h.update(str(p.name).encode() + b"\0" + p.read_bytes() + b"\0")
    dest = javatools.cache() / "oracle" / h.hexdigest()[:16]
    if not (dest / "ok").exists():
        tmp = dest.with_name(dest.name + f".tmp{os.getpid()}")
        shutil.rmtree(tmp, ignore_errors=True)
        (tmp / "adapter").mkdir(parents=True)
        (tmp / "tool").mkdir()
        compile_oracle(port, tmp / "adapter", tmp / "tool")
        (tmp / "ok").write_text("")
        shutil.rmtree(dest, ignore_errors=True)
        try:
            tmp.rename(dest)
        except OSError:  # another run made it first
            shutil.rmtree(tmp, ignore_errors=True)
    return dest / "adapter", dest / "tool"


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
    ap.add_argument("--smoke", action="store_true", help=f"the inner-loop check: seed {SMOKE_SEED}, {SMOKE_TICKS} ticks")
    ap.add_argument("--jobs", type=int, default=0, help="parallel processes (default: two per seed, up to the CPU count)")
    args = ap.parse_args(argv)
    if args.smoke:
        args.seeds, args.ticks = [SMOKE_SEED], getattr(sc, "SMOKE_TICKS", SMOKE_TICKS)

    java = Path(javatools.find_java())
    sep = ";" if sys.platform == "win32" else ":"
    ANALYSIS.mkdir(exist_ok=True)
    total = 0
    with tempfile.TemporaryDirectory(prefix="pop_oracle_") as tmp:
        tmp = Path(tmp)
        classes, data = tmp / "classes", tmp / "data"
        for d in (classes, data):
            d.mkdir()
        adapter, tool = compiled_oracle(port)
        for f in EXTRACTED.rglob("*"):
            if f.is_file() and f.suffix == ".class":
                dest = classes / f.relative_to(EXTRACTED)
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(rewrite_system(f.read_bytes()))
            elif f.is_file() and "META-INF" not in f.parts:
                dest = data / f.relative_to(EXTRACTED)  # resources keep their folders (/d/s.bin, /data/3d/...)
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(f.read_bytes())
        copy_manifest(EXTRACTED, data)
        flatten(port, java, classes, tmp)
        spin_yield(java, tool, classes, port.logs / "oracle-spin-waits.txt")
        fonts = tmp / "fonts.txt"
        font_metrics(args.exe, EXTRACTED, fonts, tmp)
        # adapter first, so its API classes are found before nothing else; the game loads resources
        # through Class.getResourceAsStream on bootstrap classes, i.e. as java.base resources (root
        # files), and through OracleSyst.resource (SpinYield's rewrite: files in folders too, from
        # the data folder on the boot class path)
        boot = sep.join([str(adapter), str(tool), str(classes), str(data)])
        props = [f"-D{k}={v}" for k, v in {**oracle_props(port.oracle), **SYS_PROPS}.items()] + [f"-Doracle.fonts={fonts}"]
        def paths(seed):
            script = args.script or tmp / f"script{seed}.txt"
            return script, ANALYSIS / f"engine-oracle-{seed}.txt", ANALYSIS / f"engine-native-{seed}.txt"

        def run_java(seed, extra=()):
            script, java_trace, _ = paths(seed)
            cmd = [str(java), "-Djava.awt.headless=true", *JVM_CHARSET, *os.environ.get("J2PK_JVM_OPTS", "").split(), *props, f"-Xbootclasspath/a:{boot}",
                   f"--patch-module=java.base={data}", "EngineOracle", str(script), str(args.ticks), str(seed),
                   str(java_trace), *extra]
            subprocess.run(cmd, check=True)

        def run_cpp(seed, extra=()):
            script, _, cpp_trace = paths(seed)
            cmd = [str(args.exe), "--data", str(EXTRACTED), "--ticks", str(args.ticks), "--seed", str(seed),
                   "--script", str(script), "--trace", str(cpp_trace), "--quiet", *checker_pointer(port), *extra]
            subprocess.run(cmd, check=True)

        if not args.script:
            for seed in args.seeds:
                write_script(paths(seed)[0], sc.scenario(seed, args.ticks))
        # Every seed's JVM run and native run at once (each is one process); results in seed order.
        jobs = max(1, args.jobs or min(2 * len(args.seeds), os.cpu_count() or 1))
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            futures = {seed: (pool.submit(run_java, seed), pool.submit(run_cpp, seed)) for seed in args.seeds}
            for seed in args.seeds:
                for f in futures[seed]:
                    f.result()
        for seed in args.seeds:
            _, java_trace, cpp_trace = paths(seed)
            run_java_dump = lambda extra, s=seed: run_java(s, extra)
            run_cpp_dump = lambda extra, s=seed: run_cpp(s, extra)
            a, b = java_trace.read_text().splitlines(), cpp_trace.read_text().splitlines()
            states = sorted({int(line.split()[2]) for line in a})
            for i, (x, y) in enumerate(zip(a, b)):
                if x != y:
                    dj, dc = ANALYSIS / "engine-oracle-dump.txt", ANALYSIS / "engine-native-dump.txt"
                    run_java_dump((str(i), str(dj)))
                    run_cpp_dump(("--dump", str(i), str(dc)))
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


