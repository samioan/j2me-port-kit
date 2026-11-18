"""Hash generated trees so a refactor can prove its output is byte-identical.

usage:
  treehash.py save  <out.json> <dir>...     record SHA-256 of every file under each dir
  treehash.py check <saved.json> <dir>...   compare; prints a summary and the first differences

Line endings are hashed as they are on disk. Exit code 1 when anything differs.
"""
import hashlib
import json
import sys
from pathlib import Path


def scan(dirs):
    out = {}
    for d in dirs:
        root = Path(d)
        for p in sorted(root.rglob("*")):
            if p.is_file():
                out[f"{root.as_posix()}/{p.relative_to(root).as_posix()}"] = hashlib.sha256(p.read_bytes()).hexdigest()
    return out


def main():
    if len(sys.argv) < 4 or sys.argv[1] not in ("save", "check"):
        print(__doc__)
        return 2
    mode, path, dirs = sys.argv[1], Path(sys.argv[2]), sys.argv[3:]
    now = scan(dirs)
    if mode == "save":
        path.write_text(json.dumps(now, indent=0, sort_keys=True), encoding="utf-8")
        print(f"saved {len(now)} files from {len(dirs)} dir(s)")
        return 0
    old = json.loads(path.read_text(encoding="utf-8"))
    changed = [k for k in now if k in old and now[k] != old[k]]
    added = [k for k in now if k not in old]
    removed = [k for k in old if k not in now]
    same = len(now) - len(changed) - len(added)
    if not (changed or added or removed):
        print(f"identical: {same} files")
        return 0
    print(f"DIFFERENT: {same} same, {len(changed)} changed, {len(added)} added, {len(removed)} removed")
    for label, items in (("changed", changed), ("added", added), ("removed", removed)):
        for k in items[:10]:
            print(f"  {label}: {k}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
