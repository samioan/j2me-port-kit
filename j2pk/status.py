"""j2pk status: where this port stands, in a few lines.

The PORT_STATUS.md phase (the first unchecked item) and the next TODO, the gates' last results
(from evidence.json; failed ones by name) and whether the kit submodule is behind the kit.
"""
from . import ports as P


def main(port, argv) -> int:
    st, kv = P.status(port.root), P.kit_version(port)
    print(f"{port.title} ({port.id})")
    if st["file"]:
        print(f"phase {st['done'] + (0 if st['done'] == st['total'] else 1)}/{st['total']}: {st['phase'] or 'all done'}")
        if st["todo"]:
            print(f"next TODO ({st['todos']} open): {st['todo']}")
    else:
        print("no PORT_STATUS.md (the repo predates j2pk new)")
    rows = P.gates(port)
    ok = [g["name"] for g in rows if g["state"] == "ok"]
    bad = [g for g in rows if g["state"] == "FAIL"]
    never = [g["name"] for g in rows if g["state"] == "-"]
    when = max((g["when"] for g in rows if g["when"]), default="")
    line = f"gates: {len(ok)}/{len(rows)} ok" + (f", last run {when}" if when else "")
    if never:
        line += f"; not run: {', '.join(never)}"
    print(line)
    for g in bad:
        print(f"  FAIL {g['name']}: {g['last'][:110]}  (log: {g['log'].name if g['log'] else '-'})")
    if kv["port"].startswith("("):
        print("kit: no kit/ submodule")
    elif not kv["current"]:
        n = kv["behind"]
        print(f"kit: {kv['port']}, {n if n is not None else 'some'} commit(s) behind {kv['kit']}"
              " (git -c protocol.file.allow=always submodule update --remote kit)")
    return 1 if bad else 0
