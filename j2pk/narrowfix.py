"""j2pk narrowing --fix [--write]: find the WIDEN entries that make the narrowing counts match.

For every method `j2pk narrowing` reports with more i2b/i2s/i2c than the original, this widens one
byte/short/char local of that method at a time, recompiles only that class against the rest, and
keeps the widen that brings the counts closest to the original without moving any count away from
it; it repeats until the counts match or nothing helps. Each kept widen is a normal WIDEN entry
(kit/j2pk/reference.py `widen`); --write adds them to tools/fixes.py with the counts as evidence.
Methods it cannot match (fewer casts than the original, call-target findings, a declaration that is
not unique in the method) are listed for a hand fix.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from . import javatools, narrowing
from .outline import methods as outline_methods
from .reference import method_patch, widen

PRIM = {"B": "byte", "S": "short", "C": "char", "I": "int", "Z": "boolean", "J": "long", "F": "float", "D": "double"}
DECL = re.compile(r"(?<![\w])((?:byte|short|char) var\d+)\b(?=\s*[=;,:])")


def param_types(desc: str) -> list[str]:
    out, i, params = [], 0, desc[1:desc.index(")")]
    while i < len(params):
        dims = 0
        while params[i] == "[":
            dims, i = dims + 1, i + 1
        if params[i] == "L":
            j = params.index(";", i)
            base, i = params[i + 1:j].rsplit("/", 1)[-1], j + 1
        else:
            base, i = PRIM[params[i]], i + 1
        out.append(base + "[]" * dims)
    return out


def src_types(sig: str) -> list[str]:
    params = sig[sig.index("(") + 1:sig.rindex(")")].strip()
    if not params:
        return []
    return [re.sub(r"\s+", "", p.strip().rsplit(" ", 1)[0]).rsplit(".", 1)[-1] for p in params.split(",")]


def distance(counts, target) -> int:
    return sum(abs(counts[k] - target[k]) for k in narrowing.OPS)


def main(port, argv) -> int:
    report, _ = narrowing.findings(port)
    details = list(narrowing.DETAILS)
    javac, javap = javatools.jdk_tool("javac"), javatools.jdk_tool("javap")
    sep = ";" if sys.platform == "win32" else ":"
    stubs = javatools.classpath(port.stubs)
    pkg = port.package + "." if port.package else ""
    entries, manual = [], [l for l in report if "call targets differ" in l or "not found" in l]
    with tempfile.TemporaryDirectory(prefix=f"{port.id}_nfix_") as tmp:
        base = Path(tmp) / "base"
        base.mkdir()
        subprocess.run([str(javac), "-nowarn", "-proc:none", "-encoding", "UTF-8", "--release", "8", "-cp", stubs,
                        "-d", str(base), *map(str, sorted(port.src.rglob("*.java")))], check=True, capture_output=True)
        for n, (cls, key, original, rebuilt) in enumerate(details):
            label = f"{cls}.{key[0]}{key[1]}"
            path = next(iter(sorted(port.src.rglob(f"{cls}.java"))))
            text = path.read_text(encoding="utf-8")
            lines = text.split("\n")
            want = param_types(key[1])
            hits = [m for m in outline_methods(lines) if m[2] == key[0] and src_types(m[3]) == want]
            if len(hits) != 1:
                manual.append(f"{label}: method not located in {path.name}")
                continue
            start, end = hits[0][0], hits[0][1]
            header = lines[start - 1]
            body = "\n".join(lines[start - 1:end])
            moves = candidates(lines[start:end], body)
            current, counts, chosen = text, dict(rebuilt), []
            trial_dir = Path(tmp) / f"t{n}"
            trials = 0

            def trial(steps):
                nonlocal trials
                candidate = current
                for step in steps:
                    candidate = apply(candidate, path.name, header, step)
                trials += 1
                out = trial_dir / str(trials)
                (out / "src").mkdir(parents=True)
                (out / "src" / path.name).write_text(candidate, encoding="utf-8", newline="\n")
                r = subprocess.run([str(javac), "-nowarn", "-proc:none", "-encoding", "UTF-8", "--release", "8",
                                    "-cp", f"{base}{sep}{stubs}", "-d", str(out), str(out / "src" / path.name)],
                                   capture_output=True, text=True)
                if r.returncode != 0:
                    return None
                narrowing.PACKAGE = port.package
                got, _ = narrowing.methods(javap, f"{out}{sep}{base}", pkg + cls)
                return {k: got.get(key, {}).get(k, 0) for k in narrowing.OPS}, candidate

            while distance(counts, original) and moves:
                best = None
                # single moves first; pairs only when no single move helps (two locals assigned to each other)
                for group in ([(m,) for m in moves], connected(moves, body),
                              [(a, b) for i, a in enumerate(moves) for b in moves[i + 1:]]):
                    if len(group) > MAX_PAIRS:
                        break
                    for steps in group:
                        res = trial(steps)
                        if res is None:
                            continue
                        c, candidate = res
                        if all(abs(c[k] - original[k]) <= abs(counts[k] - original[k]) for k in narrowing.OPS) \
                                and distance(c, original) < distance(counts, original):
                            if best is None or distance(c, original) < distance(best[1], original):
                                best = (steps, c, candidate)
                    if best is not None:
                        break
                if best is None:
                    break
                steps, counts, current = best
                chosen += steps
                moves = [m for m in moves if m not in steps]
            if not chosen:
                manual.append(f"{label}: no widen or conditional cast helps (original {original}, rebuilt {rebuilt})")
                continue
            entries.append((path.name, header, chosen, original, rebuilt, counts))
            state = "matches" if not distance(counts, original) else f"still {counts}"
            print(f"{label}: {', '.join(describe(s) for s in chosen)} -> {state}")
    for line in manual:
        print(f"by hand: {line}")
    if "--write" in argv and entries:
        fixes = port.root / "tools" / "fixes.py"
        s = fixes.read_text(encoding="utf-8")
        if "METHOD_PATCHES" not in s:
            s = s.rstrip("\n") + ("\n\n# (file, first line of the method, old, new): exact text, once inside that method.\n"
                                  "METHOD_PATCHES: list[tuple[str, str, str, str]] = [\n]\n")
        show = lambda c: {k: v for k, v in c.items() if v}  # noqa: E731
        for kind, head in (("widen", "WIDEN: list[tuple[str, str, str]] = [\n"),
                           ("cond", "METHOD_PATCHES: list[tuple[str, str, str, str]] = [\n")):
            add = ""
            for fname, header, chosen, original, rebuilt, counts in entries:
                mine = [st for st in chosen if st[0] == kind]
                if not mine:
                    continue
                add += f"    # j2pk narrowing --fix: original {show(original)}, rebuilt {show(rebuilt)} -> {show(counts)}\n"
                for st in mine:
                    add += f"    ({fname!r}, {header!r}, {st[1]!r}),\n" if kind == "widen" else \
                           f"    ({fname!r}, {header!r}, {st[1]!r}, {st[2]!r}),\n"
            i = s.index(head) + len(head)
            j = s.index("\n]", i - 1) + 1
            s = s[:j] + add + s[j:]
        fixes.write_text(s, encoding="utf-8", newline="\n")
        print(f"wrote {sum(len(e[2]) for e in entries)} entr(ies) to tools/fixes.py; run j2pk reference, then j2pk narrowing")
    return 0 if not manual else 1


MAX_PAIRS = 120
FITS = {"byte": (-128, 127), "short": (-32768, 32767), "char": (0, 65535)}
COND = re.compile(r"\((byte|short|char)\)\(([^()?:]+(?:\([^()]*\))?) \? (-?\d+) : (-?\d+)\)")


def candidates(body_lines, body):
    """Moves to try in one method: widen a byte/short/char local declared once, or cast the two
    constants of a `(byte)(c ? K1 : K2)` instead of the conditional (the original's shape)."""
    inner = "\n".join(body_lines)
    out = [("widen", d) for d in sorted({m.group(1) for m in DECL.finditer(inner)})
           if len(re.findall(r"\b" + re.escape(d) + r"\b", body)) == 1]
    for m in COND.finditer(inner):
        old = m.group(0)
        # only when both constants fit: (byte)3072 is a constant 0, which matches the original's
        # narrowing count but not its value (Assassin's Creed II d.d, a byte-typed shared stack value)
        lo, hi = FITS[m.group(1)]
        if body.count(old) == 1 and all(lo <= int(k) <= hi for k in (m.group(3), m.group(4))):
            out.append(("cond", old, f"{m.group(2)} ? ({m.group(1)}){m.group(3)} : ({m.group(1)}){m.group(4)}"))
    return out


def connected(moves, body):
    """Widens of locals assigned to one another (`a = b`), as one group each: widening only one of
    them leaves an int-to-byte assignment that does not compile."""
    widens = [m for m in moves if m[0] == "widen"]
    name = {m: m[1].split()[1] for m in widens}
    parent = {m: m for m in widens}

    def root(m):
        while parent[m] != m:
            m = parent[m]
        return m

    for a in widens:
        for b in widens:
            if a != b and re.search(rf"\b{name[a]} = {name[b]}\b", body):
                parent[root(a)] = root(b)
    groups = {}
    for m in widens:
        groups.setdefault(root(m), []).append(m)
    return [tuple(g) for g in groups.values() if len(g) > 1]


def apply(text, fname, header, step):
    return widen(text, fname, header, step[1]) if step[0] == "widen" else method_patch(text, fname, header, step[1], step[2])


def describe(step):
    return f"widen {step[1]}" if step[0] == "widen" else f"cast constants in {step[1]}"
