#!/usr/bin/env python3
"""Generate native engine sources from the reference Java.

    j2pk translate              # <id>/src -> <id>/port/gen (the shipped game)
    j2pk translate --vanilla    # unpatched translation -> <id>/analysis/gen_vanilla

Steps: copy <id>/src/*.java to a scratch directory, apply the asserting port patches in
tools/port_patches.py (every entry must match its stated number of times), add kit/java/port
(PortNative) and tools/port_java (same names replace the kit's),
compile-check against the MIDP stubs, then translate the classes in port.json's "emit" (+ port
classes) to C++17 with kit/java/J2Cpp.java (compiled once per version into the tool cache).
Only the files whose content changed are written, so Ninja rebuilds only what they affect; the
result is byte-identical to writing every file.

The reference tree <id>/src is never modified. <id>/port/gen is generated; do not edit it.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from . import javatools
from .config import KIT, game_module

EXPORTS = [f"--add-exports=jdk.compiler/com.sun.tools.javac.{p}=ALL-UNNAMED" for p in ("api", "code", "tree", "util")]


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def j2cpp_classes(javac) -> Path:
    """J2Cpp compiled once per version of J2Cpp.java (javac on it costs about a second per run)."""
    import hashlib
    source = KIT / "java" / "J2Cpp.java"
    key = hashlib.sha256(source.read_bytes()).hexdigest()[:16]
    dest = javatools.cache() / "j2cpp" / key
    if not (dest / "J2Cpp.class").exists():
        tmp = dest.with_name(key + ".tmp")
        shutil.rmtree(tmp, ignore_errors=True)
        tmp.mkdir(parents=True)
        run([javac, *EXPORTS, "-nowarn", "-d", tmp, source])
        shutil.rmtree(dest, ignore_errors=True)
        tmp.rename(dest)
    return dest


def sync_tree(staging: Path, out: Path):
    """Make out/*.cpp|*.h equal to staging; files whose bytes are unchanged are not rewritten, so
    they keep their timestamps and Ninja does not rebuild them. Returns (changed, removed) names."""
    changed, removed = [], []
    new = {f.name for f in staging.iterdir()}
    for old in list(out.glob("*.cpp")) + list(out.glob("*.h")):
        if old.name not in new:
            old.unlink()
            removed.append(old.name)
    for f in sorted(staging.iterdir()):
        dest = out / f.name
        data = f.read_bytes()
        if not dest.exists() or dest.read_bytes() != data:
            dest.write_bytes(data)
            changed.append(f.name)
    return changed, removed


def class_names(port) -> dict:
    """Original class name -> reference name, from <id>/docs/names.map's "class <old> <new>" lines."""
    names = {}
    path = port.docs / "names.map"
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            p = line.split()
            if len(p) == 3 and p[0] == "class":
                names[p[1]] = p[2]
    return names


KEYWORDS = {"abstract", "assert", "boolean", "break", "byte", "case", "catch", "char", "class", "const",
            "continue", "default", "do", "double", "else", "enum", "extends", "final", "finally", "float",
            "for", "goto", "if", "implements", "import", "instanceof", "int", "interface", "long", "native",
            "new", "package", "private", "protected", "public", "return", "short", "static", "strictfp",
            "super", "switch", "synchronized", "this", "throw", "throws", "transient", "try", "void",
            "volatile", "while", "true", "false", "null"}


def field_order(port, javap) -> str:
    """Each game class's fields in class-file order, by source name ("Class f1 f2 ..." lines): the order
    EngineOracle fingerprints them in. J2Cpp's state capture follows it, whatever order the decompiler
    declared them in (Sporeflower groups them differently from the class file)."""
    origin = port.analysis / "classes"
    if not origin.exists():
        return ""
    classes, fields = {}, {}
    merged = port.analysis / "names.merged.map"
    for line in (merged.read_text(encoding="utf-8").splitlines() if merged.exists() else []):
        p = line.split()
        if len(p) == 3 and p[0] == "class":
            classes[p[1]] = p[2]
        elif len(p) == 3 and p[0] == "field":
            fields[p[1]] = p[2]
    lines = []
    for c in sorted(origin.rglob("*.class")):
        name = c.relative_to(origin).with_suffix("").as_posix()
        out = subprocess.run([str(javap), "-p", "-s", "-cp", str(origin), name.replace("/", ".")],
                             capture_output=True, text=True, check=True).stdout.splitlines()
        simple = name.rsplit("/", 1)[-1]
        order, pending = [], None
        for line in out:
            m = re.match(r"^  (?:[\w$.\[\]<>, ]+ )?([\w$]+);$", line)
            if m:
                pending = m.group(1)
                continue
            m = re.match(r"^    descriptor: (\S+)$", line)
            if m and pending:
                f, d = pending, m.group(1)
                new = fields.get(f"{simple}.{f}:{d}") or fields.get(f"{simple}.{f}") or (f + "_" if f in KEYWORDS else f)
                order.append(new)
                pending = None
            elif not line.startswith("    "):
                pending = None
        lines.append(" ".join([classes.get(simple, simple), *order]))
    return "\n".join(lines) + "\n"


def cpp_member(name: str, class_names, clashing=()) -> str:
    """A field's C++ name, as J2Cpp's safe(): a trailing _ when it is a C++ reserved word (J2Cpp's
    CPP_RESERVED, read from its source) or an emitted class's name; _x when some class declares
    both name and name_ (clashing: J2Cpp's CLASHING, clashing_fields)."""
    text = (KIT / "java" / "J2Cpp.java").read_text(encoding="utf-8")
    block = text[text.index("CPP_RESERVED = new HashSet<>(Arrays.asList("):]
    reserved = set(re.findall(r'"(\w+)"', block[:block.index("));")]))
    if name not in reserved and name not in set(class_names):
        return name
    return name + "_x" if name in set(clashing) else name + "_"


_MEMBER_FIELD = re.compile(r"((?:(?:public|private|protected|static|final|transient|volatile)\s+)*)"
                           r"[\w$\[\]<>.]+\s+[\w$]+\s*=")
_MEMBER_STATIC_BLOCK = re.compile(r"static\s*\{")


def _members(text: str):
    """(is an interface, [member chunks]) of a class's source: the lines at the member indent
    (Vineflower 3 spaces, Sporeflower 4), each running to the next member."""
    lines = text.splitlines()
    head = next((k for k, l in enumerate(lines) if l[:1].strip() and re.search(r"\b(class|interface)\b", l)), None)
    if head is None:
        return False, []
    interface = re.search(r"\binterface\b", lines[head]) is not None
    indent = next((len(l) - len(l.lstrip(" ")) for l in lines[head + 1:] if l.strip()), 0)
    if not indent:
        return interface, []
    chunks, cur = [], None
    for l in lines[head + 1:]:
        if len(l) > indent and l[:indent] == " " * indent and l[indent] != " ":
            cur = [l[indent:]]
            chunks.append(cur)
        elif cur is not None:
            cur.append(l)
    return interface, chunks


_FIELD_DECL = re.compile(r"(?:(?:public|private|protected|static|final|transient|volatile)\s+)*"
                         r"[\w$\[\]<>.]+\s+([\w$]+)\s*[=;]")


def declared_fields(text: str) -> set:
    """The names of the fields a class's source declares."""
    return {m.group(1) for c in _members(text)[1] if (m := _FIELD_DECL.match(c[0]))}


def clashing_fields(sources) -> set:
    """Field names N some class declares beside a field N_ (J2Cpp's CLASHING)."""
    out = set()
    for text in sources:
        own = declared_fields(text)
        out |= {f for f in own if f + "_" in own}
    return out


def static_initializers(text: str) -> str:
    """The static field initializers and static blocks of a class's source (all of an interface's
    fields are static), joined: what its <clinit> runs. Members are the lines at the member indent
    (Vineflower 3 spaces, Sporeflower 4), each running to the next member."""
    interface, chunks = _members(text)
    out = []
    for c in chunks:
        first = c[0]
        if _MEMBER_STATIC_BLOCK.match(first):
            out.append("\n".join(c))
        elif (m := _MEMBER_FIELD.match(first)) and (interface or "static" in m.group(1).split()):
            out.append("\n".join(c))
    return "\n".join(out)


def clinit_order(emit, sources: dict) -> list:
    """The emitted classes in emit order, except that a class whose static initializers read
    another emitted class (`int i_ = n.a;`) comes after it, as the JVM's first-use initialization
    has it. A cycle keeps emit order. sources: {class: source text}."""
    deps = {}
    for c in emit:
        init = static_initializers(sources.get(c, ""))
        deps[c] = {d for d in emit if d != c and re.search(rf"(?<![\w$.]){re.escape(d)}\s*\.", init)}
    order, left = [], list(emit)
    while left:
        ready = next((c for c in left if deps[c] <= set(order)), left[0])
        order.append(ready)
        left.remove(ready)
    return order


def port_header(port) -> str:
    """gen/game_port.h: portClinitAll() (the emitted game classes' static initializers, in port.json
    emit order but after the classes their initializers read: clinit_order) and portCapture() (the state fingerprint in the order kit/oracle/EngineOracle.java
    hashes it: port.json oracle.classes, per class its statics with the canvas's fields after the
    canvas class's statics, then the game objects held in statics in the same class order)."""
    names = class_names(port)
    o = port.oracle
    lines = ["// Generated by j2pk translate from port.json (emit, oracle). Do not edit.",
             "#pragma once", '#include "game_gen.h"', "", "namespace j2me {", "",
             "// The JVM runs these lazily (first use); call them in an order where no initializer reads",
             "// a class that is not initialized yet (the usual case: none reads another's statics).",
             "inline void portClinitAll() {"]
    emitted = [names.get(c, c) for c in port.emit]
    sources = {n: (port.src / f"{n}.java").read_text(encoding="utf-8")
               for n in emitted if (port.src / f"{n}.java").exists()}
    lazy = {names.get(c, c) for c in port.lazy_init}
    late = [names.get(c, c) for c in port.late_init]
    lines += [f"    {c}::clinit();" for c in clinit_order(emitted, sources) if c not in lazy and c not in late]
    clashing = clashing_fields(sources.values())
    # then the port's own classes (tools/port_java: PortConfig, PortMenu...), which read the game's
    port_classes = sorted(p.stem for p in (port.tools / "port_java").glob("*.java")
                          if p.stem not in port.emit and p.stem not in port.native_stubs)
    lines += [f"    {c}::clinit();" for c in port_classes]
    lines += ["}"]
    # port.json late_init: after startApp and showNotify, where EngineOracle initializes oracle.classes
    lines += ["", "// port.json late_init: classes whose initializer reads what startApp set up; the glue runs",
              "// this after startApp (and showNotify), as the oracle initializes them.",
              "inline void portClinitLate() {"]
    lines += [f"    {c}::clinit();" for c in late]
    lines += ["}"]
    # Runnables: the emitted classes whose source implements Runnable (the generated classes share
    # no run() base, so a started thread is dispatched by type).
    emitted = [names.get(c, c) for c in port.emit]
    runnables = []
    for n in emitted:
        path = port.src / f"{n}.java"
        if path.exists() and re.search(r"\bclass\s+" + re.escape(n) + r"\b[^{]*\bimplements\b[^{]*\bRunnable\b",
                                       path.read_text(encoding="utf-8", errors="replace")):
            runnables.append(n)
    lines += ["", "// Runs a started Runnable of the game's (engine_sched's Config::run).",
              "inline void portRun(const Ref<Object>& r) {"]
    lines += [f"    if (jinstanceof<{n}>(r)) {{ jcast<Ref<{n}>>(r)->run(); return; }}" for n in runnables]
    # a java.util.Timer's thread (jrt.h TimerThread), which runs the game's TimerTask
    lines += ["    if (jinstanceof<TimerThread>(r)) { jcast<Ref<TimerThread>>(r)->run(); return; }"]
    lines += ["    (void)r;", "}"]
    # CommandListeners: the emitted classes whose source implements CommandListener, for a high-level
    # screen's commands (midp.h Screen::fire; Displayable::commandHook, set by the glue).
    listeners = []
    for n in emitted:
        path = port.src / f"{n}.java"
        if path.exists() and re.search(r"\bclass\s+" + re.escape(n) + r"\b[^{]*\bimplements\b[^{]*\bCommandListener\b",
                                       path.read_text(encoding="utf-8", errors="replace")):
            listeners.append(n)
    lines += ["", "// Calls a CommandListener of the game's commandAction (a Form's or Alert's command).",
              "inline void portCommandAction(const Ref<Object>& l, const Ref<Object>& c, const Ref<Object>& d) {"]
    lines += [f"    if (jinstanceof<{n}>(l)) {{ jcast<Ref<{n}>>(l)->commandAction(jcast<Ref<Command>>(c), "
              f"jcast<Ref<Displayable>>(d)); return; }}" for n in listeners]
    lines += ["    (void)l; (void)c; (void)d;", "}"]
    lines += ["", "// port.json oracle.show_notify: call the canvas's showNotify after startApp, as the phone does",
              "// when setCurrent shows it (EngineOracle does the same).",
              f"constexpr bool kShowNotifyAtStart = {'true' if o.get('show_notify') else 'false'};",
              "// port.json oracle.input \"block\": key and touch events run at the game thread's next",
              "// sleep/yield, not at the tick start (sched::Config::inputAtBlock; EngineOracle the same).",
              f"constexpr bool kInputAtBlock = {'true' if o.get('input') == 'block' else 'false'};",
              "// port.json oracle.frame_ms: a painted tick lasts at least this many ms (sched::Config::frameMs).",
              f"constexpr int kFrameMs = {int(o.get('frame_ms', 0))};",
              "// port.json oracle.audio \"mixed\": WAV on its own channel beside the music (sched::Config::audioMixed).",
              f"constexpr bool kAudioMixed = {'true' if o.get('audio') == 'mixed' else 'false'};"]
    if o.get("midlet") and o.get("canvas"):
        lines += ["", f"using PortMidlet = {names.get(o['midlet'], o['midlet'])};",
                  f"using PortCanvas = {names.get(o['canvas'], o['canvas'])};"]
        # port.json oracle.state (original names, the canvas's static int; the first that exists):
        # the glue's gameState(), the trace's third column on both sides
        state = None
        merged = port.analysis / "names.merged.map"
        fields = {}  # "Class.field" (original) -> renamed field, static ints
        for line in (merged.read_text(encoding="utf-8").splitlines() if merged.exists() else []):
            p = line.split()
            if len(p) == 3 and p[0] == "field" and p[1].endswith(":I"):
                fields[p[1][:-2]] = p[2]
        wanted = o.get("state") or []
        owner = "PortCanvas"
        for name in (wanted.split("|") if isinstance(wanted, str) else wanted):
            # "field" (the canvas's) or "Class.field" (another class's static int; original names)
            cls, _, fld = name.rpartition(".")
            cls = cls or o["canvas"]
            state = fields.get(f"{cls}.{fld}", fld)
            if cls != o["canvas"]:
                owner = names.get(cls, cls)
            break
        lines += ["", "// port.json oracle.state: the game's state field (EngineOracle's trace column 3).",
                  f"inline jint portState() {{ return {f'{owner}::{cpp_member(state, emitted, clashing)}' if state else '0'}; }}"]
    if o.get("classes"):
        canvas = names.get(o["canvas"], o["canvas"])
        lines += ["", "// The state fingerprint, in EngineOracle's order.",
                  f"inline void portCapture(StateSink& sink, {canvas}* canvas) {{"]
        ignored = []  # port.json oracle.ignore: original Class.field -> original class + source field
        merged = port.analysis / "names.merged.map"
        renamed = {}
        for line in (merged.read_text(encoding="utf-8").splitlines() if merged.exists() else []):
            p = line.split()
            if len(p) == 3 and p[0] == "field":
                renamed[p[1].split(":")[0]] = p[2]
                renamed[p[1]] = p[2]  # Class.field:DESC, one of several same-named fields
        for entry in o.get("ignore") or []:
            cls, _, fld = entry.partition(".")
            ignored.append(f"{cls}.{renamed.get(entry, fld.split(':')[0])}")
        if ignored:
            lines.append("    sink.ignored = {" + ", ".join(f'"{x}"' for x in ignored) + "};")
        for c in o["classes"]:
            lines.append(f'    sink.prefix = "{c}."; {names.get(c, c)}::portDumpStatics(sink);')
            if c == o["canvas"]:
                lines.append("    if (canvas != nullptr) canvas->portDumpFields(sink);")
        for c in o["classes"]:
            lines.append(f"    {names.get(c, c)}::portDumpObjects(sink);")
        if o.get("walk_canvas_objects"):
            lines.append("    if (canvas != nullptr) canvas->portDumpFieldObjects(sink); // oracle.walk_canvas_objects")
        lines += ["}"]
    lines += ["", "} // namespace j2me", ""]
    return chr(10).join(lines)


def main(port, argv) -> int:
    vanilla = "--vanilla" in argv
    ROOT = port.root
    src, port_java, out = port.src, port.tools / "port_java", port.gen
    patches = game_module(port, "port_patches")
    PORT_PATCHES = patches.PORT_PATCHES if patches else []
    NATIVE_STUBS = set(port.native_stubs)
    names = class_names(port)
    EMIT = ",".join(names.get(c, c) for c in port.emit)  # original or reference names
    if vanilla:
        out = port.analysis / "gen_vanilla"
    java = Path(javatools.find_java())
    javac = javatools.jdk_tool("javac")
    classpath = javatools.classpath(port.stubs)
    with tempfile.TemporaryDirectory(prefix="pop_port_") as tmp:
        tmp = Path(tmp)
        work = tmp / "src"
        work.mkdir()
        texts = {p.name: p.read_text(encoding="utf-8") for p in sorted(src.glob("*.java"))}
        extra = []
        if not vanilla:
            for fname, old, new, count in PORT_PATCHES:
                found = texts[fname].count(old)
                if found != count:
                    sys.exit(f"port patch expected {count} match(es), found {found} in {fname}: {old[:70]!r}")
                texts[fname] = texts[fname].replace(old, new)
            # the kit's port classes (PortNative), then the game's, which replace same-named ones
            port_sources = {p.name: p for p in (KIT / "java" / "port").glob("*.java")}
            port_sources.update({p.name: p for p in port_java.glob("*.java")})
            for path in sorted(port_sources.values(), key=lambda p: p.name):
                texts[path.name] = path.read_text(encoding="utf-8")
                if path.stem not in NATIVE_STUBS:
                    extra.append(path.stem)
        for name, text in texts.items():
            (work / name).write_text(text, encoding="utf-8", newline="\n")
        tool = j2cpp_classes(javac)
        emit = ",".join([*extra, EMIT])
        out.mkdir(parents=True, exist_ok=True)
        staging = tmp / "gen"
        order = tmp / "field_order.txt"
        order.write_text(field_order(port, javatools.jdk_tool("javap")), encoding="utf-8")
        lazy = ",".join(class_names(port).get(c, c) for c in [*port.lazy_init, *port.late_init])
        run([java, *EXPORTS, f"-Dj2cpp.fieldOrder={order}", f"-Dj2cpp.lazy={lazy}", "-cp", tool, "J2Cpp", classpath, staging, emit,
             *sorted(work.glob("*.java"))])
        (staging / "game_port.h").write_text(port_header(port), encoding="utf-8", newline="\n")
        changed, removed = sync_tree(staging, out)
        total = len(list(staging.iterdir()))
        print(f"wrote {len(changed)} of {total} files -> {out.relative_to(ROOT)}"
              + (f" ({', '.join(changed[:6])}{' ...' if len(changed) > 6 else ''})" if 0 < len(changed) < total else "")
              + (f"; removed {len(removed)}" if removed else ""))
    return 0
