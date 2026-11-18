"""Run a translated port's gates with timing; one line per stage, full logs in <id>/analysis/logs/.

usage: gates.py <repo> <id> [--wide W] [--stages a,b,...] [--baseline FILE] [--save-baseline FILE]

Stages (default: all, in this order):
  reference   tools/build_reference.py        (decompile, rename, fixes, compile-check)
  narrowing   tools/check_narrowing.py
  translate   tools/gen_port.py
  hash        generated trees vs --baseline   (<id>/decompiled, <id>/src, <id>/port/gen)
  debug       <id>/port/build.bat Debug       (build + ctest)
  release     <id>/port/build.bat Release
  oracle      tools/check_engine.py           (original class files vs the Release checker)
  replay      checker --verify-replay at the base width and --wide, seeds 1 and 3
  dist        <id>/port/build_dist.bat        (package + check_dist.ps1)

This is the seed of `j2pk verify` (plan, Phase 4).
"""
import argparse
import importlib.util
import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ALL = ["reference", "narrowing", "translate", "hash", "debug", "release", "oracle", "replay", "dist"]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("repo", type=Path)
    ap.add_argument("id")
    ap.add_argument("--wide", type=int, default=0, help="wide width for the replay stage")
    ap.add_argument("--stages", default=",".join(ALL))
    ap.add_argument("--baseline", type=Path, help="tree hashes to compare against (hash stage)")
    ap.add_argument("--save-baseline", type=Path, help="write tree hashes here (hash stage)")
    ap.add_argument("--replay-ticks", type=int, default=2500)
    a = ap.parse_args()
    repo, gid = a.repo.resolve(), a.id
    logs = repo / gid / "analysis" / "logs"
    logs.mkdir(parents=True, exist_ok=True)
    py = sys.executable
    trees = [str(repo / gid / d) for d in ("decompiled", "src", "port/gen")]
    checker = repo / gid / "port" / "build" / "Release" / f"pop_{gid}_check.exe"
    results = {}

    def run(name, cmd, cwd=repo, tail=1):
        t0 = time.time()
        log = logs / f"{name}.log"
        with log.open("w", encoding="utf-8", errors="replace") as f:
            rc = subprocess.run(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT).returncode
        dt = time.time() - t0
        lines = [l for l in log.read_text(encoding="utf-8", errors="replace").splitlines() if l.strip()]
        last = " | ".join(lines[-tail:]) if lines else ""
        status = "ok" if rc == 0 else f"FAIL rc={rc}"
        print(f"{name:10s} {status:10s} {dt:7.1f}s  {last[:160]}", flush=True)
        results[name] = {"ok": rc == 0, "seconds": round(dt, 1), "last": last}
        return rc == 0

    def replay():
        spec = importlib.util.spec_from_file_location("ce", repo / "tools" / "check_engine.py")
        ce = importlib.util.module_from_spec(spec)
        sys.path.insert(0, str(repo / "tools"))
        spec.loader.exec_module(ce)
        ok = True
        for seed in (1, 3):
            script = logs / f"replay-script{seed}.txt"
            ce.write_script(script, ce.scenario(seed, a.replay_ticks))
            for w in [0] + ([a.wide] if a.wide else []):
                extra = ["--width", str(w)] if w else []
                name = f"replay-s{seed}-w{w or 'base'}"
                ok &= run(name, [str(checker), "--data", str(repo / gid / "extracted"), "--ticks", str(a.replay_ticks),
                                 "--seed", str(seed), "--script", str(script), "--verify-replay", "--quiet", *extra])
        return ok

    ok = True
    for st in a.stages.split(","):
        if st == "reference":
            ok &= run(st, [py, "tools/build_reference.py"])
        elif st == "narrowing":
            passed = run(st, [py, "tools/check_narrowing.py"])
            accepted_file = repo / gid / "docs" / "narrowing_accepted.txt"
            if not passed and accepted_file.exists():
                # findings equal to the accepted list (each checked equivalent) count as a pass
                strip = lambda l: l.split("  #", 1)[0].rstrip()
                accepted = {strip(l) for l in accepted_file.read_text(encoding="utf-8").splitlines()
                            if l.strip() and not l.startswith("#")}
                found = {l.rstrip() for l in (logs / "narrowing.log").read_text(encoding="utf-8").splitlines()
                         if l.strip() and "finding(s)" not in l}
                new, gone = sorted(found - accepted), sorted(accepted - found)
                passed = not new
                print(f"{'':10s} {'ok' if passed else 'FAIL':10s} {len(found)} finding(s): {len(found) - len(new)} accepted,"
                      f" {len(new)} new, {len(gone)} accepted no longer found", flush=True)
                for l in new[:10]:
                    print(f"{'':21s}new: {l[:150]}")
                results[st]["ok"] = passed
            ok &= passed
        elif st == "translate":
            ok &= run(st, [py, "tools/gen_port.py"])
        elif st == "hash":
            if a.save_baseline:
                ok &= run(st, [py, str(HERE / "treehash.py"), "save", str(a.save_baseline), *trees])
            if a.baseline:
                ok &= run(st, [py, str(HERE / "treehash.py"), "check", str(a.baseline), *trees], tail=3)
        elif st in ("debug", "release"):
            ok &= run(st, ["cmd", "/c", str(repo / gid / "port" / "build.bat"), st.capitalize()], tail=2)
        elif st == "oracle":
            ok &= run(st, [py, "tools/check_engine.py"])
        elif st == "replay":
            ok &= replay()
        elif st == "dist":
            ok &= run(st, ["cmd", "/c", str(repo / gid / "port" / "build_dist.bat")])
        else:
            print(f"unknown stage {st}")
            return 2
        if not ok and st in ("reference", "translate", "debug", "release"):
            print(f"stopped: later stages need {st}")
            break
    (logs / "gates.json").write_text(json.dumps(results, indent=1), encoding="utf-8")
    print("ALL GATES PASS" if ok else "GATES FAILED", f"(logs: {logs})")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
