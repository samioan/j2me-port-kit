"""j2pk verify [--stages a,b] [--baseline F] [--save-baseline [F]]: every gate, one line each.

Stages: reference narrowing translate hash debug release oracle replay dist (default: all).
Full logs: <id>/analysis/logs/<stage>.log; a summary in evidence.json there (merged: each run
replaces only the stages it ran, stamped with "at").
  hash      generated trees (<id>/decompiled, src, port/gen) vs the baseline (default
            <id>/analysis/treehash.json; --save-baseline writes it after a change you accept)
  replay    checker --verify-replay at the base width and port.json's wide_width, seeds 1 and 3
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

from . import treehash
from .oracle import checker_pointer
from .config import KIT, game_module
from .script import write_script

ALL = ["reference", "narrowing", "translate", "hash", "debug", "release", "oracle", "replay", "dist"]
STOP_AFTER_FAIL = {"reference", "translate", "debug", "release"}


def now():
    return time.strftime("%Y-%m-%d %H:%M")


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk verify")
    ap.add_argument("--stages", default=",".join(ALL))
    ap.add_argument("--baseline", type=Path)
    ap.add_argument("--save-baseline", type=Path, nargs="?", const=True)
    ap.add_argument("--replay-ticks", type=int, default=None,
                    help="ticks of the replay gate (default: tools/scenarios.py REPLAY_TICKS, else 2500)")
    a = ap.parse_args(argv)
    logs, root = port.logs, port.root
    j2pk = [sys.executable, str(KIT / "j2pk.py")]
    trees = [port.decompiled, port.src, port.gen]
    results = {}

    def run(name, cmd, tail=1):
        t0 = time.time()
        log = logs / f"{name}.log"
        with log.open("w", encoding="utf-8", errors="replace") as f:
            rc = subprocess.run([str(c) for c in cmd], cwd=root, stdout=f, stderr=subprocess.STDOUT).returncode
        dt = time.time() - t0
        lines = [l for l in log.read_text(encoding="utf-8", errors="replace").splitlines() if l.strip()]
        last = " | ".join(lines[-tail:]) if lines else ""
        print(f"{name:16s} {'ok' if rc == 0 else 'FAIL':5s} {dt:6.1f}s  {last[:150]}", flush=True)
        results[name] = {"ok": rc == 0, "seconds": round(dt, 1), "last": last, "at": now()}
        return rc == 0

    def hash_stage():
        t0 = time.time()
        default = port.analysis / "treehash.json"
        if a.save_baseline:
            target = default if a.save_baseline is True else a.save_baseline
            treehash.save(target, trees)
            ok, msg = True, f"baseline saved: {target}"
        else:
            baseline = a.baseline or default
            ok, msg = True, "no baseline yet (j2pk verify --stages hash --save-baseline)"
            if baseline.exists():
                ok, msg = treehash.check(baseline, trees)
        print(f"{'hash':16s} {'ok' if ok else 'FAIL':5s} {time.time() - t0:6.1f}s  {msg[:150]}", flush=True)
        results["hash"] = {"ok": ok, "last": msg, "at": now()}
        return ok

    def replay():
        sc = game_module(port, "scenarios")
        ok = True
        ticks = a.replay_ticks or getattr(sc, "REPLAY_TICKS", 2500)  # long enough to reach gameplay
        widths = [0] + ([port.wide_width] if port.wide_width else [])
        for seed in (1, 3):
            script = logs / f"replay-script{seed}.txt"
            write_script(script, sc.scenario(seed, ticks))
            for w in widths:
                extra = ["--width", str(w)] if w else []
                ok &= run(f"replay-s{seed}-{'base' if not w else w}",
                          [port.checker, "--data", port.extracted, "--ticks", ticks, "--seed", seed,
                           "--script", script, "--verify-replay", "--quiet", *checker_pointer(port), *extra])
        return ok

    ok = True
    for st in a.stages.split(","):
        if st in ("reference", "narrowing", "translate", "oracle"):
            good = run(st, [*j2pk, st], tail=1)
        elif st == "hash":
            good = hash_stage()
        elif st in ("debug", "release"):
            good = run(st, ["cmd", "/c", port.game / "port" / "build.bat", st.capitalize()], tail=2)
        elif st == "replay":
            good = replay()
        elif st == "dist":
            good = run(st, ["cmd", "/c", port.game / "port" / "build_dist.bat"])
        else:
            print(f"unknown stage {st}")
            return 2
        ok &= good
        if not good and st in STOP_AFTER_FAIL:
            print(f"stopped: later stages need {st}")
            break
    ev_path = logs / "evidence.json"
    try:
        evidence = json.loads(ev_path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        evidence = {}
    for st in a.stages.split(","):  # requested stages: old results go, even if a stop skipped them
        evidence = {k: v for k, v in evidence.items() if k != st and not (st == "replay" and k.startswith("replay-"))}
    evidence.update(results)
    ev_path.write_text(json.dumps(evidence, indent=1), encoding="utf-8")
    print(("ALL GATES PASS" if ok else "GATES FAILED") + f"  (logs: {logs.relative_to(root)})")
    return 0 if ok else 1
