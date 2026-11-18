"""j2pk docs [--check]: fill the generated sections of the port's Markdown files.

A section is the text between two markers, anywhere in a .md file of the repo (README.md, AGENTS.md,
PORT_STATUS.md, <id>/docs/*.md, .github/*.md):

    <!-- j2pk:evidence -->
    ...replaced by j2pk docs...
    <!-- /j2pk:evidence -->

Everything outside the markers is the port's own text and is never touched. A section's content is
<id>/docs/docs.json's entry of that name (a string, or a list of lines), rendered with @@NAME@@
placeholders: any docs.json or port.json key in capitals (@@TITLE@@, @@BASE_WIDTH@@, @@RATE@@) and
the gate results from <id>/analysis/logs/evidence.json:

    @@ORACLE_TICKS@@ (12,073)  @@ORACLE_SCENARIOS@@ (6)  @@ORACLE_AT@@
    @@REPLAY_TICKS@@ (world ticks over all replay runs)  @@REPLAY_WIDTHS@@ (352 and 740)
    @@NARROWING@@ (its last line)  @@VERIFIED_AT@@ (the newest gate result)

Built-in sections (used when docs.json has no entry of that name):
    evidence   one sentence: oracle ticks and scenarios, replay widths, when
    verify     the gates' last results as a table (PORT_STATUS.md's "Last verify")

A section that needs a result the gates do not have (no passing oracle, say) is kept as it is and
reported. --check writes nothing and exits 1 when a section would change (for CI or a hook).
"""
import argparse
import json
import re
import sys
from pathlib import Path

from . import ports as P

SECTION = re.compile(r"(<!-- j2pk:([a-z0-9_-]+) -->\n)(.*?)(<!-- /j2pk:\2 -->)", re.S)
PLACEHOLDER = re.compile(r"@@([A-Z0-9_]+)@@")
SKIP_DIRS = {".git", "kit", "roms", "extracted", "decompiled", "src", "analysis", "gen", "dist", "build", "node_modules"}


class Missing(Exception):
    """A placeholder whose value the gates do not have yet."""


def evidence_values(ev: dict) -> dict:
    """Placeholder values from evidence.json; a failed or missing gate gives no value."""
    out = {}
    o = ev.get("oracle", {})
    m = re.search(r"(\d+) ticks, (\d+) scenario", o.get("last", ""))
    if o.get("ok") and m:
        out["ORACLE_TICKS"] = f"{int(m.group(1)):,}"
        out["ORACLE_SCENARIOS"] = m.group(2)
        out["ORACLE_AT"] = o.get("at", "")
    replays = {k: v for k, v in ev.items() if k.startswith("replay-")}
    if replays and all(v.get("ok") for v in replays.values()):
        per_seed, widths = {}, []  # replay-s<seed>-<width>: each seed's ticks once, not once per width
        for k, v in replays.items():
            seed, w = k.split("-")[1], k.rsplit("-", 1)[-1]
            m = re.search(r"(\d+) world ticks", v.get("last", ""))
            per_seed[seed] = max(per_seed.get(seed, 0), int(m.group(1)) if m else 0)
            if w not in widths:
                widths.append(w)
        out["REPLAY_TICKS"] = f"{sum(per_seed.values()):,}"
        out["REPLAY_WIDTHS_RAW"] = widths
    n = ev.get("narrowing", {})
    if n.get("ok"):
        out["NARROWING"] = n.get("last", "")
    when = [v.get("at", "") for v in ev.values() if isinstance(v, dict) and v.get("at")]
    if when:
        out["VERIFIED_AT"] = max(when)
    return out


def values_for(port, docs: dict, ev: dict) -> dict:
    vals = {k.upper(): v for k, v in port.data.items() if isinstance(v, (str, int, float))}
    vals.update({"ID": port.id, "TITLE": port.title, "EXE": port.exe or port.id, "BASE_WIDTH": port.base_width,
                 "WIDE_WIDTH": port.wide_width})
    vals.update({k.upper(): v for k, v in docs.items() if isinstance(v, (str, int, float))})
    vals.update(evidence_values(ev))
    raw = vals.pop("REPLAY_WIDTHS_RAW", None)
    if raw is not None:
        names = [str(port.base_width or "base") if w == "base" else w for w in raw]
        vals["REPLAY_WIDTHS"] = " and ".join(names) if len(names) < 3 else ", ".join(names[:-1]) + " and " + names[-1]
    return vals


def render(text: str, vals: dict, depth: int = 0) -> str:
    """Placeholders may name a docs.json entry that has placeholders itself (@@EVIDENCE@@)."""
    def sub(m):
        if m.group(1) not in vals:
            raise Missing(m.group(1))
        v = str(vals[m.group(1)])
        return render(v, vals, depth + 1) if depth < 4 else v
    return PLACEHOLDER.sub(sub, text)


def builtin(name: str, port, vals: dict, ev: dict):
    if name == "evidence":
        text = ("The Release engine at the original @@BASE_WIDTH@@ width matches the original class files "
                "field for field over @@ORACLE_TICKS@@ fuzzed ticks in @@ORACLE_SCENARIOS@@ scenario(s); "
                "state under random input, not pixels.")
        if "REPLAY_WIDTHS" in vals:
            text += " Replaying the recorded frames reproduces @@REPLAY_TICKS@@ world ticks exactly at @@REPLAY_WIDTHS@@."
        return text + " (`j2pk verify`, @@ORACLE_AT@@.)"
    if name == "verify":
        if not ev:
            return "(none yet)"
        rows = ["| Gate | Result | When | Last line |", "|---|---|---|---|"]
        for g in P.gates(port):
            last = (g["last"] or "").replace("|", "/")[:100]
            rows.append(f"| {g['name']} | {g['state']} | {g['when'] or ''} | {last} |")
        return "\n".join(rows)
    return None


def doc_files(root: Path):
    for p in sorted(root.rglob("*.md")):
        rel = p.relative_to(root)
        if not any(part in SKIP_DIRS for part in rel.parts[:-1]):
            yield p


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk docs", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="write nothing; exit 1 if a section would change")
    a = ap.parse_args(argv)
    docs_path = port.game / "docs" / "docs.json"
    try:
        docs = json.loads(docs_path.read_text(encoding="utf-8")) if docs_path.exists() else {}
    except ValueError as e:
        print(f"{docs_path.relative_to(port.root)}: {e}")
        return 2
    docs = {k: v for k, v in docs.items() if not k.startswith("_")}
    ev = P.evidence(port)
    vals = values_for(port, docs, ev)

    changed, kept, unknown, total = [], [], [], 0
    for path in doc_files(port.root):
        text = path.read_text(encoding="utf-8")
        if "<!-- j2pk:" not in text:
            continue
        rel = path.relative_to(port.root).as_posix()
        names = []

        def fill(m):
            nonlocal total
            name = m.group(2)
            total += 1
            body = docs.get(name)
            if isinstance(body, list):
                body = "\n".join(body)
            if body is None:
                body = builtin(name, port, vals, ev)
            if body is None:
                unknown.append(f"{rel}:{name}")
                return m.group(0)
            try:
                new = render(body, vals).rstrip("\n") + "\n"
            except Missing as e:
                kept.append(f"{rel}:{name} (no {e.args[0]} yet)")
                return m.group(0)
            if new != m.group(3):
                names.append(name)
            return m.group(1) + new + m.group(4)

        out = SECTION.sub(fill, text)
        if names:
            changed.append(f"{rel}: {', '.join(names)}")
            if not a.check:
                path.write_text(out, encoding="utf-8", newline="\n")

    verb = "would change" if a.check else "wrote"
    for line in changed:
        print(f"{verb} {line}")
    for line in kept:
        print(f"kept {line}")
    if unknown:
        print(f"no docs.json entry or built-in for: {', '.join(unknown)}")
    facts = []
    if "ORACLE_TICKS" in vals:
        facts.append(f"oracle {vals['ORACLE_TICKS']} ticks, {vals['ORACLE_SCENARIOS']} scenario(s) ({vals['ORACLE_AT']})")
    if "REPLAY_WIDTHS" in vals:
        facts.append(f"replay 0 mismatches at {vals['REPLAY_WIDTHS']}")
    print(f"docs: {total} section(s), {len(changed)} file(s) {'out of date' if a.check else 'updated'}"
          + (f"; {'; '.join(facts)}" if facts else "; no passing oracle in evidence.json"))
    if total == 0:
        print("no <!-- j2pk:NAME --> sections in any .md file (see j2pk docs --help)")
    return 1 if (a.check and changed) or unknown else 0
