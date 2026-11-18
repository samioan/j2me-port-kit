"""Hashes of generated trees, so a refactor can prove its output is byte-identical."""
import hashlib
import json
from pathlib import Path


def scan(dirs):
    out = {}
    for d in dirs:
        root = Path(d)
        for p in sorted(root.rglob("*")):
            if p.is_file():
                out[f"{root.name}/{p.relative_to(root).as_posix()}"] = hashlib.sha256(p.read_bytes()).hexdigest()
    return out


def save(path, dirs):
    now = scan(dirs)
    Path(path).write_text(json.dumps(now, indent=0, sort_keys=True), encoding="utf-8")
    return len(now)


def check(path, dirs):
    old = json.loads(Path(path).read_text(encoding="utf-8"))
    now = scan(dirs)
    changed = [k for k in now if k in old and now[k] != old[k]]
    added = [k for k in now if k not in old]
    removed = [k for k in old if k not in now]
    if not (changed or added or removed):
        return True, f"identical: {len(now)} files"
    first = (changed + added + removed)[:3]
    return False, f"{len(changed)} changed, {len(added)} added, {len(removed)} removed: {', '.join(first)}"
