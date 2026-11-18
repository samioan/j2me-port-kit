"""The reference pipeline: extract the JAR, decompile, rename, apply the asserting fixes, compile-check.

    j2pk reference              extract (if needed), decompile, rename, fix, compile-check
    j2pk reference --jar PATH   use this JAR (copied to roms/)

Writes <id>/extracted (JAR contents, ignored), <id>/decompiled (raw Vineflower output) and
<id>/src (renamed reference Java: <id>/docs/names.map + the automatic renames + tools/fixes.py).

tools/fixes.py of the game holds the decompiler-artifact fixes, each with its bytecode evidence:
  PATCHES    [(file, old, new)]                  exact text, must match once
  WIDEN      [(file, method first line, decl)]   a byte/short/char local the bytecode treats as int
  OVERLOADS  [(file, regex, replacement, count)] calls Java would resolve to another overload
  COND_CASTS [(file, count)]                     (short)(c ? K1 : K2) -> c ? (short)K1 : (short)K2
  apply(texts)                                   optional: further method-scoped repairs
"""
import hashlib
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from collections import defaultdict
from pathlib import Path, PurePosixPath

from . import javatools
from .config import KIT, game_module

RENAMER_SRC = KIT / "java" / "ChRenamer.java"
SPLITTER_SRC = KIT / "java" / "SplitLocals.java"


def method_patch(text: str, fname: str, method: str, old: str, new: str) -> str:
    """Replace `old` (exactly once) inside one method, the one whose header line is `method`."""
    if text.count(method + "\n") != 1:
        sys.exit(f"method patch: method line not unique in {fname}: {method.strip()!r}")
    start = text.index(method + "\n")
    end = text.find("\n   }\n", start)
    body = text[start:end]
    if body.count(old) != 1:
        sys.exit(f"method patch: expected one {old!r} in {fname} {method.strip()!r}, found {body.count(old)}")
    return text[:start] + body.replace(old, new) + text[end:]


def widen(text: str, fname: str, method: str, decl: str) -> str:
    if text.count(method + "\n") != 1:
        sys.exit(f"widen: method line not unique in {fname}: {method.strip()!r}")
    start = text.index(method + "\n")
    end = text.find("\n   }\n", start)
    body = text[start:end]
    hits = re.findall(r"\b" + re.escape(decl) + r"\b", body)
    if len(hits) != 1:
        sys.exit(f"widen: expected one {decl!r} in {fname} {method.strip()!r}, found {len(hits)}")
    body = re.sub(r"\b" + re.escape(decl) + r"\b", "int " + decl.split()[1], body)
    return text[:start] + body + text[end:]


def type_code(desc: str, class_prefix: str = "") -> str:
    """A short readable code for a field type: I -> i, [B -> Ab, Lfoo; -> foo (or Lfoo with the
    "L" prefix, for games whose classes are named i, b, c... like the primitive codes)."""
    arrays = len(desc) - len(desc.lstrip("["))
    base = desc[arrays:]
    code = class_prefix + base[1:-1].rsplit("/", 1)[-1] if base.startswith("L") else base.lower()
    return "A" * arrays + code


def auto_names(classes: Path, javap: Path, class_prefix: str = "") -> list[str]:
    """Rename map lines for members the obfuscator made Java-illegal.

    Bytecode may give several fields of one class the same name (told apart by type), and several
    methods the same name and parameters (told apart by return type). Java source cannot; each such
    member gets the name plus its type code, keyed by descriptor (kit/java/ChRenamer.java).
    """
    tc = lambda d: type_code(d, class_prefix)  # noqa: E731
    lines = []
    parents, declared, all_fields, statics = {}, {}, {}, {}
    for c in sorted(classes.rglob("*.class")):
        name = c.relative_to(classes).with_suffix("").as_posix()
        out = subprocess.run([str(javap), "-p", "-s", "-cp", str(classes), name.replace("/", ".")],
                             capture_output=True, text=True, check=True).stdout.splitlines()
        sup = re.search(r"class [\w.$]+ extends ([\w.$]+)", "\n".join(out[:3]))
        parents[name] = sup.group(1).replace(".", "/") if sup else None
        fields, methods = defaultdict(list), defaultdict(list)
        declared[name] = methods
        pending = None
        for line in out:
            m = re.match(r"^  (?:[\w$.\[\]<>, ]+ )?([\w$]+)(\(.*\))?(?: throws .*)?;$", line)
            if m:
                pending = (m.group(1), m.group(2) is not None)
                continue
            m = re.match(r"^    descriptor: (\S+)$", line)
            if m and pending:
                member, is_method = pending
                if is_method:
                    d = m.group(1)
                    methods[(member, d[:d.index(")") + 1])].append(d)
                else:
                    fields[member].append(m.group(1))
                pending = None
        all_fields[name] = fields
        code = subprocess.run([str(javap), "-c", "-p", "-cp", str(classes), name.replace("/", ".")],
                              capture_output=True, text=True, check=True).stdout
        statics[name] = set(re.findall(r"// (?:Field|Method) ([\w$/]+)\.[\w$<>]+:", "\n".join(
            l for l in code.splitlines() if re.search(r": (?:get|put)static |: invokestatic ", l))))
        simple = name.rsplit("/", 1)[-1]
        for member, descs in fields.items():
            if len(descs) > 1:
                lines += [f"field {simple}.{member}:{d} {member}_{tc(d)}" for d in descs]
        for (member, params), descs in methods.items():
            if len(descs) > 1:
                lines += [f"method {simple}.{member}{d} {member}_{tc(d[d.index(')') + 1:])}" for d in descs]
    # A field named like a class that its class (or a subclass) uses statically: javac reads `g.a()` as a
    # call on the field `g`, not on class `g`. The field takes its type code.
    for name in sorted(statics):
        n, visible = name, {}
        while n in all_fields:
            for member, descs in all_fields[n].items():
                visible.setdefault(member, (n, descs))
            n = parents.get(n)
        for owner in sorted(statics[name]):
            hit = visible.get(owner.rsplit("/", 1)[-1])
            if owner != name and owner in all_fields and hit and len(hit[1]) == 1:
                decl, (d,) = hit
                line = f"field {decl.rsplit('/', 1)[-1]}.{owner.rsplit('/', 1)[-1]}:{d} {owner.rsplit('/', 1)[-1]}_{tc(d)}"
                if line not in lines:
                    lines.append(line)
    # A subclass method with the parameters of an inherited one but another return type (it does not
    # override it in the bytecode; Java would require it to) is renamed the same way. And a subclass
    # method that overrides a renamed one (same name and descriptor) must take the same new name, or
    # it would stop overriding it.
    renamed = {}
    for line in lines:
        kind, key, new = line.split()
        if kind == "method":
            renamed[key] = new
    done = set(lines)

    def add(line):
        if line not in done:
            lines.append(line)
            done.add(line)
            kind, key, new = line.split()
            renamed[key] = new

    def depth(n):
        d = 0
        while parents.get(n) in declared:
            n, d = parents[n], d + 1
        return d

    for name in sorted(declared, key=depth):
        methods = declared[name]
        simple = name.rsplit("/", 1)[-1]
        for (member, params), descs in methods.items():
            if len(descs) > 1:
                continue
            p = parents.get(name)
            while p in declared:
                psimple = p.rsplit("/", 1)[-1]
                inherited = declared[p].get((member, params), [])
                if descs[0] in inherited and f"{psimple}.{member}{descs[0]}" in renamed:
                    add(f"method {simple}.{member}{descs[0]} {renamed[f'{psimple}.{member}{descs[0]}']}")
                    break
                if inherited and descs[0] not in inherited:
                    add(f"method {simple}.{member}{descs[0]} {member}_{tc(descs[0][descs[0].index(')') + 1:])}")
                    break
                p = parents.get(p)

    # Override groups: every class in an inheritance chain that declares the same name and
    # descriptor as a renamed method takes the same new name (upwards too).
    def chain(n):
        out = []
        while n in declared:
            out.append(n)
            n = parents.get(n)
        return out

    changed = True
    while changed:
        changed = False
        for name in declared:
            for anc in chain(name)[1:]:
                for (member, params), descs in declared[name].items():
                    for d in descs:
                        if d not in declared[anc].get((member, params), []):
                            continue
                        a_key = f"{anc.rsplit('/', 1)[-1]}.{member}{d}"
                        s_key = f"{name.rsplit('/', 1)[-1]}.{member}{d}"
                        if a_key in renamed and s_key not in renamed:
                            add(f"method {s_key} {renamed[a_key]}")
                            changed = True
                        elif s_key in renamed and a_key not in renamed:
                            add(f"method {a_key} {renamed[s_key]}")
                            changed = True
    return lines


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], check=True, **kw)


def extract(port, jar: Path) -> None:
    data = jar.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if digest != port.sha256:
        sys.exit(f"{jar.name}: SHA-256 {digest} is not the supported build ({port.sha256})")
    out = port.extracted
    with zipfile.ZipFile(jar) as archive:
        for entry in archive.infolist():
            path = PurePosixPath(entry.filename)
            if path.is_absolute() or ".." in path.parts or "\\" in entry.filename or ":" in entry.filename:
                sys.exit(f"unsafe archive entry: {entry.filename}")
        if archive.testzip() is not None:
            sys.exit("archive CRC check failed")
        out.mkdir(parents=True, exist_ok=True)
        for old in out.rglob("*"):
            if old.is_file():
                old.unlink()
        archive.extractall(out)
    print(f"extracted {jar.name} -> {out.relative_to(port.root)}", flush=True)


# `T v = new T; <statements> v./* $VF: Unable to resugar constructor */<init>(args);`: the bytecode
# allocates before statements (a lazy init) and constructs after them. Nothing can touch an
# unconstructed object, so allocating at the construction is the same program.
_UNRESUGARED = re.compile(r"^([ \t]*)([\w.$]+(?:<[^\n;]*>)?) (\w+) = new ([\w.$]+);\n((?:(?![ \t]*\3\.)[^\n]*\n)*?)"
                          r"[ \t]*\3\./\* \$VF: Unable to resugar constructor \*/<init>\(([^\n]*)\);$", re.M)


def resugar_constructors(texts: dict) -> int:
    total = 0
    for name, text in texts.items():
        texts[name], n = _UNRESUGARED.subn(lambda m: f"{m[5]}{m[1]}{m[2]} {m[3]} = new {m[4]}({m[6]});", text)
        total += n
    return total


_UNREPORTED = re.compile(r"^(.*\.java):(\d+): error: unreported exception ([\w.$]+); must be caught or declared to be thrown", re.M)
_METHOD_HEAD = re.compile(r"^   [^\s=;][^=;]*\)( throws [\w.$, ]+)? \{$")


# The checked exceptions of CLDC/MIDP by simple name (javac's message gives no package).
_CHECKED = {**{e: "java.io." + e for e in ("IOException", "EOFException", "InterruptedIOException",
                                          "UnsupportedEncodingException", "UTFDataFormatException")},
            **{e: "javax.microedition.rms." + e for e in ("RecordStoreException", "RecordStoreFullException",
                                                         "RecordStoreNotFoundException", "RecordStoreNotOpenException",
                                                         "InvalidRecordIDException")},
            "MediaException": "javax.microedition.media.MediaException",
            "MIDletStateChangeException": "javax.microedition.midlet.MIDletStateChangeException",
            "ConnectionNotFoundException": "javax.microedition.io.ConnectionNotFoundException"}


def add_throws(src: Path, javac_output: str) -> int:
    """Checked exceptions are a compile-time rule the bytecode does not carry: add `throws X` to each
    method javac names (the same program). Returns the number of methods changed."""
    wanted = defaultdict(set)
    for path, line, exc in _UNREPORTED.findall(javac_output):
        lines = Path(path).read_text(encoding="utf-8").split("\n")
        i = int(line) - 1
        while i >= 0 and not _METHOD_HEAD.match(lines[i]):
            i -= 1
        if i >= 0:
            wanted[(path, i)].add(exc)
    files = defaultdict(dict)
    for (path, i), excs in wanted.items():
        files[path][i] = excs
    for path, heads in files.items():
        p = Path(path)
        lines = p.read_text(encoding="utf-8").split("\n")
        imports = set(re.findall(r"^import ([\w.$]+);$", "\n".join(lines), re.M))
        for i, excs in heads.items():
            names = sorted(next((q for q in imports if q.endswith("." + e)), _CHECKED.get(e, e)) for e in excs)
            head = lines[i][:-2]
            m = _METHOD_HEAD.match(lines[i])
            lines[i] = head + (", " if m.group(1) else " throws ") + ", ".join(names) + " {"
        p.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    return len(wanted)


def apply_fixes(port, texts: dict) -> None:
    if n := resugar_constructors(texts):
        print(f"resugared {n} constructor(s) split around other statements", flush=True)
    fx = game_module(port, "fixes")
    if fx is None:
        return
    for fname, old, new in getattr(fx, "PATCHES", []):
        if texts[fname].count(old) != 1:
            sys.exit(f"patch does not match exactly once in {fname}: {old[:60]!r}")
        texts[fname] = texts[fname].replace(old, new)
    for fname, method, decl in getattr(fx, "WIDEN", []):
        texts[fname] = widen(texts[fname], fname, method, decl)
    for fname, method, old_text, new_text in getattr(fx, "METHOD_PATCHES", []):
        texts[fname] = method_patch(texts[fname], fname, method, old_text, new_text)
    for fname, count in getattr(fx, "COND_CASTS", []):
        texts[fname], done = re.subn(r"\((short|byte)\)\(([^()?:]+(?:\([^()]*\))?) \? (-?\d+) : (-?\d+)\)",
                                     r"\2 ? (\1)\3 : (\1)\4", texts[fname])
        if done != count:
            sys.exit(f"conditional-cast fix expected {count} substitution(s) in {fname}, made {done}")
    for fname, pattern, replacement, count in getattr(fx, "OVERLOADS", []):
        texts[fname], done = re.subn(pattern, replacement, texts[fname])
        if done != count:
            sys.exit(f"overload fix expected {count} substitution(s) in {fname}, made {done}: {pattern}")
    if hasattr(fx, "apply"):
        fx.apply(texts)


def main(port, argv) -> int:
    jar = port.jar_path
    if "--jar" in argv:
        given = Path(argv[argv.index("--jar") + 1])
        jar.parent.mkdir(exist_ok=True)
        if given.resolve() != jar.resolve():
            shutil.copyfile(given, jar)
    marker = port.extracted / port.extracted_marker if port.extracted_marker else None
    extracted_ok = marker.exists() if marker else any(port.extracted.rglob("*.class")) if port.extracted.exists() else False
    if "--jar" in argv or not extracted_ok:
        if not jar.exists():
            sys.exit(f"missing {jar}; pass --jar PATH")
        extract(port, jar)

    java = Path(javatools.find_java())
    javac, javap = javatools.jdk_tool("javac"), javatools.jdk_tool("javap")
    vf = javatools.vineflower()
    sep = ";" if sys.platform == "win32" else ":"
    names = port.docs / "names.map"
    with tempfile.TemporaryDirectory(prefix=f"{port.id}_ref_") as tmp:
        tmp = Path(tmp)
        classes, raw, renamed, tool = tmp / "classes", tmp / "raw", tmp / "renamed", tmp / "tool"
        for d in (classes, raw, renamed, tool):
            d.mkdir()
        for c in port.extracted.rglob("*.class"):
            dest = classes / c.relative_to(port.extracted)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(c, dest)
        if port.split_locals:
            cp = sep.join(str(j) for j in javatools.asm())
            run([javac, "-nowarn", "-d", tool, "-cp", cp, SPLITTER_SRC])
            port.logs.mkdir(parents=True, exist_ok=True)
            run([java, "-cp", f"{cp}{sep}{tool}", "SplitLocals", classes, classes, port.logs / "split-locals.txt"])
        run([java, "-jar", vf, "-log=WARN", classes, raw])
        run([javac, "-d", tool, "-cp", vf, RENAMER_SRC])
        merged = tmp / "names.map"
        auto = auto_names(classes, javap, port.typecode_class_prefix)
        merged.write_text(names.read_text(encoding="utf-8") + "\n# automatic (build_reference.auto_names)\n" + "\n".join(auto) + "\n", encoding="utf-8")
        if auto:
            print(f"renamed {len(auto)} same-named members by type", flush=True)
        port.analysis.mkdir(exist_ok=True)
        (port.analysis / "names.merged.map").write_text(merged.read_text(encoding="utf-8"), encoding="utf-8")
        run([java, f"-Dch.map={merged}", "-cp", f"{vf}{sep}{tool}",
             "org.jetbrains.java.decompiler.main.decompiler.ConsoleDecompiler",
             "-log=WARN", "-ren=1", "-urc=ChRenamer", *port.vineflower_opts, classes, renamed])
        for sub, source in (("decompiled", raw), ("src", renamed)):
            out = port.game / sub
            out.mkdir(exist_ok=True)
            texts = {p.name: p.read_text(encoding="utf-8") for p in sorted(source.rglob("*.java"))}
            if not texts:
                sys.exit("Vineflower produced no sources")
            if sub == "src":
                apply_fixes(port, texts)
            for old in out.rglob("*.java"):
                old.unlink()
            for name, text in texts.items():
                (out / name).write_text(text, encoding="utf-8", newline="\n")
            print(f"wrote {len(texts)} files -> {out.relative_to(port.root)}", flush=True)
        build = tmp / "build"
        build.mkdir()
        for _ in range(10):
            r = subprocess.run([str(c) for c in [javac, "-nowarn", "-proc:none", "-encoding", "UTF-8", "--release", "8",
                                *port.javac_opts, "-cp", javatools.classpath(port.stubs), "-d", build,
                                *sorted(port.src.rglob("*.java"))]], capture_output=True, text=True)
            if r.returncode == 0 or not (n := add_throws(port.src, r.stdout + r.stderr)):
                break
            print(f"added throws to {n} method(s) the bytecode lets throw checked exceptions", flush=True)
        if r.returncode != 0:
            log = port.logs / "compile-errors.txt"
            log.write_text(r.stdout + r.stderr, encoding="utf-8")
            errors = [l for l in (r.stdout + r.stderr).splitlines() if ": error:" in l]
            for line in errors[:20]:
                print("  " + line.replace(str(port.root) + chr(92), ""))
            print(f"compile check: FAILED ({len(errors)} error(s); all of javac's output: {log.relative_to(port.root)})")
            print("  decompiler artifacts: fix each in tools/fixes.py with its bytecode evidence (j2pk bytecode CLASS METHOD;"
                  " kit/docs/PLAYBOOK.md lists the usual ones)")
            return 1
        (port.logs / "compile-errors.txt").unlink(missing_ok=True)  # j2pk errors reads it
        print("compile check: OK (0 errors)", flush=True)
    return 0
