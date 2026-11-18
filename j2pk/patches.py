"""j2pk patches [--check]: do the patch files still match <id>/src? (well under a second)

  tools/port_patches.py  every (file, old, new, count) is applied in order to <id>/src exactly as
                         j2pk translate does; a count that differs is reported with its entry
  tools/fixes.py         PATCHES' new text must be in <id>/src (it is the output of j2pk reference);
                         an entry that is not yet there means: run j2pk reference to apply and check it

The Claude Code hook (j2pk hook post-edit) runs this after every edit to either file.
Exit 1 on any mismatch or when a patch file does not load.
"""
import traceback

from .config import game_module


def check(port) -> tuple[bool, list[str]]:
    """(ok, lines to print)."""
    out, ok = [], True
    texts = {p.name: p.read_text(encoding="utf-8") for p in sorted(port.src.glob("*.java"))}
    if not texts:
        return True, [f"no {port.src.relative_to(port.root)} yet (j2pk reference): nothing to check"]

    def load(name):
        try:
            return game_module(port, name), None
        except Exception as e:  # a syntax or name error in the edited file
            tb = traceback.extract_tb(e.__traceback__)
            where = next((f"line {f.lineno}" for f in reversed(tb) if f.filename.endswith(f"{name}.py")), "")
            if isinstance(e, SyntaxError):
                where = f"line {e.lineno}"
            return None, f"tools/{name}.py does not load ({where}): {type(e).__name__}: {e}"

    mod, err = load("port_patches")
    if err:
        ok = False
        out.append(err)
    elif mod is not None:
        entries = getattr(mod, "PORT_PATCHES", [])
        bad = 0
        work = dict(texts)
        for i, entry in enumerate(entries):
            try:
                fname, old, new, count = entry
            except (TypeError, ValueError):
                bad += 1
                out.append(f"port_patches entry {i}: not (file, old, new, count)")
                continue
            if fname not in work:
                bad += 1
                out.append(f"port_patches entry {i}: no {fname} in {port.src.name}/")
                continue
            found = work[fname].count(old)
            if found != count:
                bad += 1
                out.append(f"port_patches entry {i} ({fname}): expected {count} match(es), found {found}: {old.strip()[:80]!r}")
            work[fname] = work[fname].replace(old, new)
        ok &= bad == 0
        out.insert(0, f"port_patches: {len(entries) - bad}/{len(entries)} entries match")

    fx, err = load("fixes")
    if err:
        ok = False
        out.append(err)
    elif fx is not None:
        pending = [(i, f, new) for i, (f, _old, new) in enumerate(getattr(fx, "PATCHES", []))
                   if f in texts and new not in texts[f] or f not in texts]
        n = len(getattr(fx, "PATCHES", []))
        line = f"fixes: {n - len(pending)}/{n} PATCHES in {port.src.name}/"
        if pending:
            ok = False
            line += " (the rest: run j2pk reference, which applies and checks them)"
            out.append(line)
            for i, f, new in pending[:5]:
                out.append(f"  fixes PATCHES entry {i} ({f}): new text not in {port.src.name}/: {new.strip()[:70]!r}")
        else:
            out.append(line)
    return ok, out


def main(port, argv) -> int:
    ok, lines = check(port)
    for line in lines[:12]:
        print(line)
    if len(lines) > 12:
        print(f"... {len(lines) - 12} more")
    return 0 if ok else 1
