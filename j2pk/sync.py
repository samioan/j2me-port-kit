"""j2pk sync [--check] [--show FILE] [--accept FILE]: template drift since `j2pk new`, and the kit version.

`j2pk new` records the template values and every rendered file's hash in .j2pk-template.json.
sync re-renders kit/templates/game with those values and compares three ways per file:
  template changed, repo untouched   sync writes the new version (--check only reports it)
  new in the template                sync adds it
  both changed                       merge by hand: --show FILE prints the kit's current version,
                                     --accept FILE marks it merged
  repo edited, template unchanged    expected (the game fills these in); not reported
After writing, the record moves to this kit commit. --check exits 1 when anything is pending.
A repo without the record (made before j2pk new) has no baseline: only the kit version is shown.
"""
import argparse
import json
import sys

from . import ports as P
from .new import RECORD, digest, render_tree, write_file


def save(port, rec, files):
    kit = P.git_head(P.KIT).split(" ")[0] or rec.get("kit")
    rec = {**rec, "kit": kit, "files": dict(sorted(files.items()))}
    (port.root / RECORD).write_text(json.dumps(rec, indent=1) + "\n", encoding="utf-8")


def template_key(new, name):
    key = name.replace("\\", "/")
    if key not in new:
        sys.exit(f"{key} is not a template file")
    return key


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk sync")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--show", metavar="FILE")
    ap.add_argument("--accept", metavar="FILE", action="append", default=[])
    a = ap.parse_args(argv)
    kv = P.kit_version(port)
    if kv["port"].startswith("("):
        print("kit: no kit/ submodule")
    else:
        n = kv["behind"] if kv["behind"] is not None else "?"
        state = "current" if kv["current"] else f"{n} commit(s) behind {kv['kit']}"
        print(f"kit: {kv['port']} ({state})")
    rec_path = port.root / RECORD
    if not rec_path.exists():
        print(f"template: no {RECORD} (the repo predates j2pk new), so no baseline to compare")
        return 0
    rec = json.loads(rec_path.read_text(encoding="utf-8"))
    new = render_tree(rec["values"])
    if a.show:
        sys.stdout.write(new[template_key(new, a.show)].decode("utf-8", "replace"))
        return 0
    if a.accept:
        for f in a.accept:
            key = template_key(new, f)
            rec["files"][key] = digest(new[key])
        save(port, rec, rec["files"])
        print(f"accepted {len(a.accept)} merged file(s)")

    update, merge, added = [], [], []
    for rel, data in new.items():
        base = rec["files"].get(rel)
        path = port.root / rel
        mine = digest(path.read_bytes()) if path.exists() else None
        theirs = digest(data)
        if base is None:
            if mine is None:
                added.append(rel)
            elif mine != theirs:
                merge.append(rel)
        elif theirs != base:
            if mine == base or mine is None:
                update.append(rel)
            elif mine != theirs:
                merge.append(rel)
    if not (update or merge or added):
        print(f"template: no drift since kit {rec.get('kit', '?')} ({len(new)} files)")
        return 0
    for title, items in (("template changed, repo untouched", update), ("new in the template", added),
                         ("both changed: merge by hand (j2pk sync --show FILE, then --accept FILE)", merge)):
        if items:
            print(f"{title}: {len(items)}")
            for rel in items:
                print(f"  {rel}")
    if a.check:
        return 1
    for rel in update + added:
        write_file(port.root / rel, new[rel])
    # files still to merge keep their old baseline, so they stay reported until --accept
    files = {k: digest(v) for k, v in new.items()}
    for rel in merge:
        if rel in rec["files"]:
            files[rel] = rec["files"][rel]
        else:
            files.pop(rel)
    save(port, rec, files)
    print(f"wrote {len(update) + len(added)} file(s); {len(merge)} left to merge")
    return 1 if merge else 0
