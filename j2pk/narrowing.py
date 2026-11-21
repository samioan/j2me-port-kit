#!/usr/bin/env python3
"""Find decompiler type-narrowing artifacts in a reference tree.

Vineflower sometimes declares an int local as byte/short/char/boolean when the bytecode only ever
stores small constants into it. Java source then narrows silently in compound assignments
(`b <<= 1`, `b += x`), which the original code never did. Such methods recompile to bytecode with
MORE i2b/i2s/i2c instructions than the original.

This recompiles <id>/src and compares, per method, the number of each narrowing instruction with
the original class files (methods are matched through docs/names.map).

    j2pk narrowing [--fix [--write]]

--fix searches widens for the count findings (j2pk/narrowfix.py); --write adds them to tools/fixes.py.
Exit status 1 if any method differs. A reported method needs an asserting WIDEN/PATCH entry in tools/build_reference.py
that restores the int local, with this tool's output as the evidence. Findings checked and
accepted as equivalent go in <id>/docs/narrowing_accepted.txt (one per line, reason after '  #');
`j2pk narrowing` then fails only on new findings.
"""
import re
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

from . import javatools
OPS = ("i2b", "i2s", "i2c")
FITS = {"i2b": ("baload", "i2b"), "i2s": ("baload", "saload", "i2b", "i2s"), "i2c": ("caload", "i2c")}
CONST_CAST = re.compile(r"\((byte|short|char)\)\s*(-?)\s*(0x[0-9A-Fa-f]+|\d+)\b(?![\w.\[(])")
CONST_RANGE = {"byte": (-128, 127), "short": (-32768, 32767), "char": (0, 65535)}
NOOP_BEFORE = {"bastore": ("i2b", "i2s", "i2c"), "sastore": ("i2s", "i2c"), "castore": ("i2s", "i2c")}


def methods(javap: Path, classpath: Path, cls: str):
    out = subprocess.run([str(javap), "-p", "-c", "-s", "-cp", str(classpath), cls], capture_output=True, text=True, check=True).stdout
    result, name, desc = {}, None, None
    pending = prev = None
    prev_counted = False
    for line in out.splitlines():
        m = re.match(r"^  (?:[\w.$\[\]<>, ]+ )?([\w$<>]+)\((.*)\)(?: throws .*)?;$", line)
        if m:
            # javap prints constructors under the class name; key them as <init> so the original and the
            # renamed class line up.
            prefix = line[:m.start(1)].split()
            ctor = m.group(1) == cls.rsplit(".", 1)[-1] and all(w in ("public", "protected", "private") for w in prefix)
            pending = "<init>" if ctor else m.group(1)
            continue
        if re.match(r"^  (?:(?:public|protected|private) )?static \{\};$", line):
            # the static initializer (without this its code counted as the method javap printed before
            # it, which differs between the original and a decompiler that orders methods otherwise);
            # some obfuscators set ACC_PUBLIC on it, and javap then prints "public static {};"
            pending = "<clinit>"
            continue
        m = re.match(r"^    descriptor: (\S+)$", line)
        if m and pending:
            name, desc = pending, m.group(1)
            result[(name, desc)] = Counter()
            pending = None
            continue
        m = re.match(r"^\s+\d+: (\w+)", line)
        # a narrowing of a value that already fits (`baload; i2s`, `i2b; i2b`) is a no-op: old
        # compilers emit it for a source cast, javac does not
        counted = bool(m and name and m.group(1) in OPS and prev not in FITS.get(m.group(1), ()))
        if counted:
            result[(name, desc)][m.group(1)] += 1
        # a narrowing right before an array store that keeps no more bits is a no-op (the store
        # truncates anyway); old compilers and optimizers drop it, javac emits it for a source cast
        if m and name and prev_counted and prev in NOOP_BEFORE.get(m.group(1), ()):
            result[(name, desc)][prev] -= 1
        if m:
            prev, prev_counted = m.group(1), counted
        # calls into the game's own classes: an overload resolved differently shows up as a changed descriptor
        m = re.match(r"^\s+\d+: invoke\w+\s+#\d+(?:,\s*\d+)?\s+// (?:Interface)?Method ([\w$/]+\.)?\"?([\w$<>]+)\"?:(\S+)$", line)
        if m and name:
            owner = (m.group(1) or cls + ".").rstrip(".").replace(".", "/")
            if PACKAGE and owner.startswith(PACKAGE + "/"):
                owner = owner[len(PACKAGE) + 1:]
            if "/" not in owner:
                result[(name, desc)][("raw", owner, m.group(2), m.group(3))] += 1
    m = re.search(r"class [\w.$]+ extends ([\w.$]+)", out)
    in_game = m and (m.group(1).startswith(PACKAGE + ".") if PACKAGE else "." not in m.group(1))
    superclass = m.group(1).rsplit(".", 1)[-1] if in_game else None
    return result, superclass


def resolve_calls(classpath: Path, javap: Path, names) -> dict:
    """Per class: methods with calls keyed "call <declaring class>(<descriptor>)".

    Old compilers name the class that declares a method as the owner of an inherited call, javac 8
    names the receiver's static type; resolving both to the declaring class makes them comparable.
    """
    parsed = {n: methods(javap, classpath, (PACKAGE + "." if PACKAGE else "") + n) for n in names}
    declared = {n: {k for k in parsed[n][0]} for n in names}

    def owner_of(owner, name, desc):
        o = owner
        while o in parsed and (name, desc) not in declared[o] and parsed[o][1]:
            o = parsed[o][1]
        # not declared by any game class: inherited from the platform (MIDlet, Canvas), not compared
        return o if o in parsed and (name, desc) in declared[o] else None

    out = {}
    for n in names:
        res = {}
        for key, counts in parsed[n][0].items():
            c = Counter()
            for k, v in counts.items():
                if isinstance(k, tuple):
                    o = owner_of(k[1], k[2], k[3])
                    if o is not None:
                        c["call " + o + k[3]] += v
                else:
                    c[k] += v
            res[key] = c
        out[n] = res
    return out


PACKAGE = ""  # package of the game's classes, set from port.json by findings()
DETAILS = []  # (renamed class, rebuilt (name, descriptor), original counts, rebuilt counts) per count finding


def findings(port) -> tuple[list, int]:
    global PACKAGE
    DETAILS.clear()
    game = port.game
    PACKAGE = port.package
    pkg = PACKAGE + "." if PACKAGE else ""
    pkg_path = PACKAGE + "/" if PACKAGE else ""
    javac, javap = javatools.jdk_tool("javac"), javatools.jdk_tool("javap")
    report = []
    print = report.append  # noqa: A001
    sep = ";" if sys.platform == "win32" else ":"
    classes, method_names = {}, {}
    # names.map plus the automatic renames build_reference.py added (same-named members)
    merged = game / "analysis" / "names.merged.map"
    for line in (merged if merged.exists() else game / "docs" / "names.map").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        parts = [x.removeprefix(PACKAGE + "/") if PACKAGE else x for x in parts]
        if len(parts) == 3 and parts[0] == "class":
            classes[parts[1]] = parts[2]
        elif len(parts) == 3 and parts[0] == "method":
            owner, rest = parts[1].split(".", 1)
            method_names[(owner, rest.split("(")[0], rest[rest.index("("):])] = parts[2]
    # every original class is checked; unrenamed ones keep their name. The classes `j2pk reference`
    # decompiled (prepared: slots split, packages flattened; the same casts) when it saved them.
    origin = game / "analysis" / "classes"
    origin = origin if origin.exists() else game / "extracted"
    for c in origin.rglob("*.class"):
        classes.setdefault(c.stem, c.stem)
    with tempfile.TemporaryDirectory(prefix="pop_narrow_") as tmp:
        build = Path(tmp)
        cp = javatools.classpath(port.stubs)
        subprocess.run([str(javac), "-nowarn", "-proc:none", "-encoding", "UTF-8", "--release", "8", "-cp", cp, "-d", str(build),
                        *map(str, sorted((game / "src").rglob("*.java")))], check=True, capture_output=True)
        bad = 0
        originals = resolve_calls(origin, javap, list(classes.keys()))
        rebuilts = resolve_calls(build, javap, list(classes.values()))
        for old, new in sorted(classes.items()):
            original = originals[old]
            rebuilt = rebuilts[new]

            def rename_desc(d):
                for o, n in classes.items():
                    d = d.replace(f"L{pkg_path}{o};", f"L{pkg_path}{n};")
                return d

            # names.map keys use Java-style parameter lists; match renamed methods by descriptor + new name
            renamed = {}
            for (owner, name, params), target in method_names.items():
                if owner == old:
                    renamed.setdefault(name, []).append(target)
            for (name, desc), counts in sorted(original.items()):
                # Vineflower appends _ to members whose obfuscated name is a Java keyword (do -> do_).
                candidates = [name] + renamed.get(name, []) + [name + "_"]
                found = key = None
                for c in candidates:
                    if (c, rename_desc(desc)) in rebuilt:
                        found, key = rebuilt[(c, rename_desc(desc))], (c, rename_desc(desc))
                        if c != name:
                            break
                if found is None:
                    # a static initializer that only stores constants: javac folds them (ConstantValue)
                    # and writes none, e.g. after reference.inline_init_helpers
                    if name == "<clinit>" and not any(counts.values()):
                        continue
                    print(f"{new}.{name}{desc}: not found in rebuilt classes")
                    bad += 1
                elif any(found[op] != counts[op] for op in OPS):
                    print(f"{new}.{name}{desc}: original {dict((k, counts[k]) for k in OPS if counts[k])} rebuilt {dict((k, found[k]) for k in OPS if found[k])}")
                    DETAILS.append((new, key, {k: counts[k] for k in OPS}, {k: found[k] for k in OPS}))
                    bad += 1
                if found is None:
                    continue
                # Calls into the game's own classes, as owner + descriptor (member names differ after
                # renaming). A decompiled call that javac resolves to another overload changes this set.
                original_calls, rebuilt_calls = Counter(), Counter()
                for key, n in counts.items():
                    if key.startswith("call "):
                        owner, d = key[5:].split("(", 1)
                        original_calls[classes.get(owner, owner) + "(" + rename_desc(d)] += n
                for key, n in found.items():
                    if key.startswith("call "):
                        rebuilt_calls[key[5:]] += n
                if original_calls != rebuilt_calls:
                    print(f"{new}.{name}{desc}: call targets differ: original-only {dict(original_calls - rebuilt_calls)} "
                          f"rebuilt-only {dict(rebuilt_calls - original_calls)}")
                    bad += 1
        # a narrowing cast on a constant that does not fit folds to another value at compile time and
        # leaves no i2b/i2s/i2c to count: (byte)3072 is 0 (a byte-typed local Vineflower fed constants)
        for f in sorted((game / "src").rglob("*.java")):
            for m in CONST_CAST.finditer(f.read_text(encoding="utf-8")):
                v = int(m.group(3), 0) * (-1 if m.group(2) else 1)
                lo, hi = CONST_RANGE[m.group(1)]
                if not lo <= v <= hi:
                    print(f"{f.name}: constant cast {m.group(0)} folds to another value (widen the local it is stored in)")
                    bad += 1
        return report, bad


def accepted(port) -> set:
    f = port.docs / "narrowing_accepted.txt"
    if not f.exists():
        return set()
    return {l.split("  #", 1)[0].rstrip() for l in f.read_text(encoding="utf-8").splitlines() if l.strip() and not l.startswith("#")}


def main(port, argv) -> int:
    if "--fix" in argv:
        from .narrowfix import main as fix
        return fix(port, argv)
    report, bad = findings(port)
    ok = accepted(port)
    new = [l for l in report if l not in ok]
    gone = sorted(ok - set(report))
    (port.logs / "narrowing-findings.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
    for l in new:
        print(f"new: {l}")
    for l in gone:
        print(f"accepted but no longer found: {l}")
    print(f"{port.id}: {len(report)} finding(s), {len(report) - len(new)} accepted, {len(new)} new")
    return 1 if new else 0
