"""j2pk bisect SEED [--ticks N] [--tick T] [--watch C.f] [--no-trace]: where do the runs part ways, and whose bug is it?

1. Runs the oracle on the original class files and on the recompiled reference source (<id>/src,
   renamed classes) with the same scenario, and compares both with the native trace of the last
   `j2pk oracle` run (<id>/analysis/engine-native-SEED.txt).
   - original != reference source: a decompile bug (fix in tools/fixes.py).
   - reference source == original but != native: a translation or glue bug (port_patches.py,
     the glue or the kit runtime); `j2pk oracle` shows the differing fields.
2. For a decompile bug, traces every method entry of the game's classes during the first differing
   tick in both runs (JDI, kit/oracle/TickTrace.java) and prints the first call that differs, with
   context, in original names. --tick T traces that tick instead of searching. --watch C.f (repeatable)
   adds every write to field C.f in that tick, with the value and the writing method + bytecode index,
   in call order: the first differing write names the method to read (j2pk method C.m --bytecode).
Traces: <id>/analysis/bisect-{original,reference}-SEED.txt. (Replaces dev/ref_oracle.py and
dev/trace_cmp.py.)
"""
import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from . import javatools, oracle
from .config import KIT, game_module
from .script import write_script


def first_diff(a, b):
    i = next((k for k, (x, y) in enumerate(zip(a, b)) if x != y), None)
    if i is None and len(a) != len(b):
        i = min(len(a), len(b))
    return i


def field_renames(port) -> dict:
    """original "Class.field" -> renamed field name (names.merged.map field lines)."""
    path = port.analysis / "names.merged.map"
    out = {}
    for line in (path.read_text(encoding="utf-8").splitlines() if path.exists() else []):
        p = line.split()
        if len(p) == 3 and p[0] == "field":
            out[p[1].split(":")[0]] = p[2]
            out[p[1]] = p[2]  # Class.field:DESC (oracle.ignore naming one of several same-named fields)
    return out


def reference_props(port, props: dict) -> dict:
    """The oracle properties for the recompiled reference source: oracle.state and oracle.ignore name
    fields, which the reference source may have renamed (EngineOracle looks them up by name)."""
    fields = field_renames(port)
    canvas = port.oracle.get("canvas", "")
    out = dict(props)
    if "oracle.state" in out:
        # "field" (the canvas's) or "Class.field", a static int: same-named fields of other types
        # (obfuscators reuse names) have other renames, so look the int up by its descriptor
        typed = {}
        path = port.analysis / "names.merged.map"
        for line in (path.read_text(encoding="utf-8").splitlines() if path.exists() else []):
            q = line.split()
            if len(q) == 3 and q[0] == "field" and q[1].endswith(":I"):
                typed[q[1][:-2]] = q[2]
        states = []
        for n in out["oracle.state"].split("|"):
            cls, _, fld = n.rpartition(".")
            renamed = typed.get(f"{cls or canvas}.{fld}", fld)
            states.append(f"{cls}.{renamed}" if cls else renamed)
        out["oracle.state"] = "|".join(states)
    if out.get("oracle.ignore"):
        out["oracle.ignore"] = ",".join(e.split(".", 1)[0] + "." + fields.get(e, e.split(".", 1)[1].split(":")[0])
                                        for e in out["oracle.ignore"].split(","))
    return out


def name_maps(port):
    """original class -> renamed, and (renamed class, renamed method) -> original method name."""
    cmap, mrev = {}, {}
    path = port.analysis / "names.merged.map"
    lines = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
    for line in lines:
        p = line.split()
        if len(p) == 3 and p[0] == "class":
            cmap[p[1]] = p[2]
    for line in lines:
        p = line.split()
        if len(p) == 3 and p[0] == "method":
            owner, rest = p[1].split(".", 1)
            mrev[(cmap.get(owner, owner), p[2])] = rest[:rest.index("(")]
    return cmap, mrev


def native_calls(port, java, javac, tt, t, jvm_args, oracle_args, script, seed, tick, pkg) -> int:
    """A translation bug: the reference source's method entries during the tick (JDI) against the
    native engine's (J2Cpp's J2ME_CALL lines, the checker's --calls), both in the source's names.
    Constructors and static initializers are left out: C++ runs a base constructor before the
    derived one's entry and initializes classes at other times than the JVM."""
    subprocess.run([str(javac), "-nowarn", "-d", str(tt), str(KIT / "oracle" / "TickTrace.java")], check=True)
    ref_out, nat_out = t / "reference.trace", t / "native.trace"
    classes = sorted({p.stem for p in port.src.rglob("*.java")})
    filters = ",".join(pkg + c for c in classes)
    opts = [x.replace(" ", "_") for x in jvm_args("reference")]
    r = subprocess.run([str(java), "-cp", str(tt), "TickTrace", str(tick), str(ref_out), filters, "--", *opts,
                        *oracle_args("reference", t / "reference.txt")], capture_output=True, text=True, timeout=1800)
    if not ref_out.exists():
        print(f"reference: no calls traced (TickTrace exit {r.returncode}): {r.stderr.strip()[-300:]}")
        return 2
    subprocess.run([str(port.checker), "--data", str(port.extracted), "--ticks", str(tick + 1), "--seed", str(seed),
                    "--script", str(script), "--calls", str(tick), str(nat_out), "--quiet", *oracle.checker_pointer(port)], check=True)
    keep = lambda lines: [l[len(pkg):] if l.startswith(pkg) else l for l in lines  # noqa: E731
                          if l and ".<init>(" not in l and ".<clinit>(" not in l]
    x = keep(ref_out.read_text().splitlines())
    y = keep(nat_out.read_text().splitlines()) if nat_out.exists() else []
    (port.analysis / f"bisect-calls-reference-{seed}.txt").write_text("\n".join(x) + "\n")
    (port.analysis / f"bisect-calls-native-{seed}.txt").write_text("\n".join(y) + "\n")
    i = first_diff(x, y)
    print(f"tick {tick}: {len(x)} calls in the reference source, {len(y)} in the native engine (source names)")
    if i is None:
        print("identical call sequences: the difference is inside a method (compare its C++ in gen/ with the source)")
        return 1
    print(f"first different call: #{i}  (reference | native)")
    for k in range(max(0, i - 8), min(max(len(x), len(y)), i + 4)):
        p = x[k] if k < len(x) else ""
        q = y[k] if k < len(y) else ""
        print(f"{'>' if k == i else ' '} {k:6d} {p:48s} | {q}")
    return 1


def main(port, argv) -> int:
    sc = game_module(port, "scenarios")
    if sc is None:
        sys.exit("tools/scenarios.py is missing")
    ap = argparse.ArgumentParser(prog="j2pk bisect")
    ap.add_argument("seed", type=int)
    ap.add_argument("--ticks", type=int, default=getattr(sc, "DEFAULT_TICKS", 2500))
    ap.add_argument("--tick", type=int, help="trace this tick (skips the search)")
    ap.add_argument("--no-trace", action="store_true", help="classify only")
    ap.add_argument("--watch", action="append", default=[], metavar="CLASS.FIELD",
                    help="also list every write to this field (original names) in the traced tick; repeatable")
    a = ap.parse_args(argv)

    java = Path(javatools.find_java())
    javac = javatools.jdk_tool("javac")
    sep = ";" if sys.platform == "win32" else ":"
    cmap, mrev = name_maps(port)
    rmap = {v: k for k, v in cmap.items()}
    names = ",".join(f"{k}={v}" for k, v in cmap.items())
    pkg = f"{port.package}." if port.package else ""
    an = port.analysis
    with tempfile.TemporaryDirectory(prefix="j2pk_bisect_") as t:
        t = Path(t)
        adapter, tool, raw, ref, orig, data, tt = (t / x for x in ("adapter", "tool", "raw", "ref", "orig", "data", "tt"))
        for d in (adapter, tool, raw, ref, orig, data, tt):
            d.mkdir()
        oracle.compile_oracle(port, adapter, tool)
        r = subprocess.run([str(javac), "-nowarn", "-proc:none", "-encoding", "UTF-8", "--release", "8", "-g",
                            *port.javac_opts, "-cp", javatools.classpath(port.stubs), "-d", str(raw),
                            *map(str, sorted(port.src.rglob("*.java")))], capture_output=True, text=True)
        if r.returncode != 0:
            print("the reference source does not compile (j2pk errors)")
            return 2
        for src_dir, dest in ((raw, ref), (port.extracted, orig)):
            for f in src_dir.rglob("*"):
                if f.is_file() and f.suffix == ".class":
                    out = dest / f.relative_to(src_dir)
                    out.parent.mkdir(parents=True, exist_ok=True)
                    out.write_bytes(oracle.rewrite_system(f.read_bytes()))
                elif f.is_file() and src_dir == port.extracted and "META-INF" not in f.parts:
                    out = data / f.relative_to(src_dir)  # resources keep their folders, as in the oracle
                    out.parent.mkdir(parents=True, exist_ok=True)
                    out.write_bytes(f.read_bytes())
        oracle.copy_manifest(port.extracted, data)
        oracle.flatten(port, java, orig, t)  # several packages: the names reference gave them
        # busy waits yield in both, as in the oracle and the translation (kit/java/SpinYield.java)
        for dest in (ref, orig):
            oracle.spin_yield(java, tool, dest, port.logs / f"bisect-spin-waits-{dest.name}.txt")
        props = {**oracle.oracle_props(port.oracle), **sc.SYS_PROPS}
        if port.checker.exists():
            fonts = t / "fonts.txt"
            oracle.font_metrics(port.checker, port.extracted, fonts, t)
            props["oracle.fonts"] = str(fonts)
        script = t / "script.txt"
        write_script(script, sc.scenario(a.seed, a.ticks))
        runs = {"original": (orig, ""), "reference": (ref, names)}
        ref_props = reference_props(port, props)
        # the reference source's fields in the class files' order (a decompiler may declare them otherwise)
        from .translate import field_order
        order = t / "field_order.txt"
        order.write_text(field_order(port, javatools.jdk_tool("javap")), encoding="utf-8")
        ref_props["oracle.fieldOrder"] = str(order)

        def jvm_args(label):
            classes, spec = runs[label]
            boot = sep.join([str(adapter), str(tool), str(classes), str(data)])  # oracle.py: resources in folders
            run_props = ref_props if label == "reference" else props
            return ["-Djava.awt.headless=true", *oracle.JVM_CHARSET, *[f"-D{k}={v}" for k, v in run_props.items()], f"-Doracle.names={spec}",
                    f"-Xbootclasspath/a:{boot}", f"--patch-module=java.base={data}"]

        def oracle_args(label, trace):
            return ["EngineOracle", str(script), str(a.ticks), str(a.seed), str(trace)]

        tick = a.tick
        if tick is None:
            traces = {}
            for label in runs:
                out = an / f"bisect-{label}-{a.seed}.txt"
                subprocess.run([str(java), *jvm_args(label), *oracle_args(label, out)], check=True,
                               stdout=subprocess.DEVNULL)
                traces[label] = out.read_text().splitlines()
            o, rf = traces["original"], traces["reference"]
            native_path = an / f"engine-native-{a.seed}.txt"
            nat = native_path.read_text().splitlines() if native_path.exists() else None
            d1 = first_diff(o, rf)
            print(f"original vs reference source: " + (f"first difference at tick {d1}" if d1 is not None
                                                        else f"identical, {len(o)} ticks"))
            if nat is not None:
                n = min(len(rf), len(nat))
                d2 = first_diff(rf[:n], nat[:n])
                print(f"reference source vs native:   " + (f"first difference at tick {d2}" if d2 is not None
                                                          else f"identical over {n} ticks") + "  (last j2pk oracle run)")
            else:
                d2 = None
                print("reference source vs native:   no native trace (run j2pk oracle)")
            if d1 is None:
                print("verdict: " + ("translation or glue bug: the decompiled source behaves like the original"
                                     if d2 is not None else "no divergence"))
                if d2 is None or a.no_trace:
                    return 0 if d2 is None else 1
                return native_calls(port, java, javac, tt, t, jvm_args, oracle_args, script, a.seed, d2, pkg)
            print("verdict: decompile bug: the recompiled source differs from the JAR (tools/fixes.py)")
            tick = d1
        if a.no_trace:
            return 1
        subprocess.run([str(javac), "-nowarn", "-d", str(tt), str(KIT / "oracle" / "TickTrace.java")], check=True)
        fields = field_renames(port)
        fields_back = {f"{cmap.get(k.split('.')[0], k.split('.')[0])}.{v}": k for k, v in fields.items()}

        def watched(label):
            """--watch entries (original Class.field) as that run's class and field names."""
            if label == "original":
                return [pkg + w for w in a.watch]
            out = []
            for w in a.watch:
                c, f = w.split(".", 1)
                out.append(f"{pkg}{cmap.get(c, c)}.{fields.get(w, f)}")
            return out

        def rename_back(line):
            """A reference run's watch line in original names (field and writer class; writer methods
            keep the source's names)."""
            head, _, at = line[2:].partition(" @ ")
            field, _, value = head.partition(" ")
            field = field[len(pkg):] if field.startswith(pkg) else field
            field = fields_back.get(field, rmap.get(field.split(".")[0], field.split(".")[0]) + "." + field.split(".", 1)[1])
            wc, _, wrest = (at[len(pkg):] if at.startswith(pkg) else at).partition(".")
            return f"= {field} {value} @ {rmap.get(wc, wc)}.{wrest}"

        calls = {}
        for label in runs:
            out = t / f"{label}.trace"
            # every game class (the source's names; the original's are the renames reversed)
            src_classes = sorted({q.stem for q in port.src.rglob("*.java")})
            cls = src_classes if label == "reference" else [rmap.get(c, c) for c in src_classes]
            filters = ",".join(pkg + c for c in cls)
            # TickTrace passes the JVM options as one space-separated string
            opts = [x.replace(" ", "_") for x in jvm_args(label)]
            watch = [f"-Dwatch.fields={','.join(watched(label))}"] if a.watch else []
            r = subprocess.run([str(java), *watch, "-cp", str(tt), "TickTrace", str(tick), str(out), filters, "--", *opts,
                                *oracle_args(label, t / f"{label}.txt")], capture_output=True, text=True, timeout=1800)
            lines = out.read_text().splitlines() if out.exists() else []
            if not lines:
                print(f"{label}: no calls traced (TickTrace exit {r.returncode}): {r.stderr.strip()[-300:]}")
                return 2
            norm = []
            for line in lines:
                if line.startswith("= "):  # a watched field write: field, value, writer (names as traced)
                    norm.append(line if label == "original" else rename_back(line))
                    continue
                c, rest = line[len(pkg):].split(".", 1) if line.startswith(pkg) else line.split(".", 1)
                name, desc = rest[:rest.index("(")], rest[rest.index("("):]
                if label == "reference":
                    for k, v in cmap.items():
                        desc = desc.replace(f"L{pkg.replace('.', '/')}{v};", f"L{pkg.replace('.', '/')}{k};")
                    name, c = mrev.get((c, name), name), rmap.get(c, c)
                norm.append(f"{c}.{name}{desc}")
            calls[label] = norm
        x, y = calls["original"], calls["reference"]
        # a write's bytecode index differs between the JAR and the recompiled class: not compared
        i = first_diff([re.sub(r" \+\d+$", "", v) for v in x], [re.sub(r" \+\d+$", "", v) for v in y])
        print(f"tick {tick}: {len(x)} calls in the original, {len(y)} in the reference source (original names)")
        if i is None:
            print("identical call sequences: the difference is inside a method (j2pk method Class.name --bytecode;"
                  " --watch Class.field lists a field's writes)")
            return 1
        print(f"first different call: #{i}")
        for k in range(max(0, i - 8), min(max(len(x), len(y)), i + 4)):
            p = x[k] if k < len(x) else ""
            q = y[k] if k < len(y) else ""
            print(f"{'>' if k == i else ' '} {k:6d} {p:48s} | {q}")
        return 1
