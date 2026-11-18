"""What the front ends (j2pk ui, dashboard, status) read: the ports next to the kit, each gate's last
result from <id>/analysis/logs/evidence.json, the kit version and the PORT_STATUS.md phase.
They only read what the commands write, and run the same commands (run_cmd)."""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

from . import config
from .config import KIT

GATES = ["reference", "narrowing", "translate", "hash", "debug", "release", "oracle", "replay", "dist"]


def discover(extra: Path | None = None) -> list:
    """Ports (config.Port) in the folders next to the kit: the kit's siblings, and when the kit is a
    submodule, the siblings of its game repo. `extra` (a repo root) is put first."""
    roots = []
    if extra:
        roots.append(extra.resolve())
    for base in {KIT.parent, KIT.parent.parent}:
        try:
            roots += sorted(d.resolve() for d in base.iterdir() if (d / "port.json").is_file())
        except OSError:
            pass
    ports, seen = [], set()
    for r in roots:
        if r in seen:
            continue
        seen.add(r)
        try:
            ports.append(config.load(r))
        except (SystemExit, ValueError, OSError) as e:
            print(f"skipped {r}: {e}", file=sys.stderr)
    return ports


def current_root() -> Path | None:
    try:
        return config.find_root()
    except SystemExit:
        return None


def evidence(port) -> dict:
    p = port.analysis / "logs" / "evidence.json"
    try:
        return json.loads(p.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def _when(entry, log: Path):
    if entry.get("at"):
        return entry["at"]
    try:
        return time.strftime("%Y-%m-%d %H:%M", time.localtime(log.stat().st_mtime))
    except OSError:
        return ""


def gates(port) -> list:
    """One dict per gate: name, state (ok | FAIL | -), seconds, when, last, log (Path or None).
    The replay gate sums its replay-* runs and points at the first failing one."""
    ev, logs = evidence(port), port.analysis / "logs"
    rows = []
    for g in GATES:
        if g == "replay":
            parts = [(k, v) for k, v in ev.items() if k.startswith("replay-")]
        else:
            parts = [(g, ev[g])] if g in ev else []
        if not parts:
            rows.append({"name": g, "state": "-", "seconds": None, "when": "", "last": "", "log": None, "runs": 0})
            continue
        bad = [(k, v) for k, v in parts if not v.get("ok")]
        key, pick = (bad or parts)[-1 if not bad else 0]
        log = logs / f"{key}.log"
        secs = [v.get("seconds") for _, v in parts if v.get("seconds") is not None]
        rows.append({"name": g, "state": "FAIL" if bad else "ok", "seconds": round(sum(secs), 1) if secs else None,
                     "when": _when(pick, log), "last": pick.get("last", ""), "log": log if log.exists() else None,
                     "runs": len(parts)})
    return rows


def git_head(path: Path) -> str:
    try:
        r = subprocess.run(["git", "-C", str(path), "log", "-1", "--format=%h %cs"], capture_output=True, text=True)
        return r.stdout.strip() if r.returncode == 0 else ""
    except OSError:
        return ""


def kit_version(port) -> dict:
    """The port's kit submodule commit against this kit's commit."""
    mine, theirs = git_head(KIT), git_head(port.root / "kit")
    behind = None
    if theirs and mine:
        r = subprocess.run(["git", "-C", str(KIT), "rev-list", "--count", f"{theirs.split()[0]}..HEAD"],
                           capture_output=True, text=True)
        behind = int(r.stdout) if r.returncode == 0 and r.stdout.strip().isdigit() else None
    return {"port": theirs or "(no kit/)", "kit": mine, "behind": behind,
            "current": bool(theirs) and theirs.split()[0] == mine.split()[0]}


def status(root: Path) -> dict:
    """PORT_STATUS.md: phase (first unchecked "N. [ ] ..." item), done/total, next TODO, last verify."""
    p = root / "PORT_STATUS.md"
    out = {"file": p.exists(), "phase": "", "done": 0, "total": 0, "todo": "", "todos": 0}
    if not p.exists():
        return out
    section = ""
    for line in p.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("## "):
            section = line[3:].strip().lower()
            continue
        m = re.match(r"\s*\d+\.\s*\[([ xX])\]\s*(.*)", line)
        if m and section.startswith("phase"):
            out["total"] += 1
            if m.group(1) != " ":
                out["done"] += 1
            elif not out["phase"]:
                out["phase"] = m.group(2).strip()
            continue
        m = re.match(r"\s*- (?:\[ \] )?(.*)", line)
        if m and section.startswith("todo") and not line.lstrip().startswith("- [x]"):
            out["todos"] += 1
            out["todo"] = out["todo"] or m.group(1).strip()
    return out


def j2pk_cmd(port, args) -> list:
    """The command line that runs `j2pk <args>` in a port: its own kit submodule, else this kit."""
    entry = port.root / "kit" / "j2pk.py"
    return [sys.executable, str(entry if entry.exists() else KIT / "j2pk.py"), *args]


def stage_args(gate: str) -> list:
    return ["verify"] if gate == "all" else ["verify", "--stages", gate]


def run_env(port) -> dict:
    return {**os.environ, "J2PK_REPO": str(port.root), "PYTHONUNBUFFERED": "1"}
