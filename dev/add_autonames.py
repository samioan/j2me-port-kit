"""Adds automatic renaming of same-named fields (and return-type-only method overloads) to a repo's
tools/build_reference.py. usage: add_autonames.py <repo>"""
import sys
from pathlib import Path

p = Path(sys.argv[1]) / "tools" / "build_reference.py"
t = p.read_text(encoding="utf-8")
if "def auto_names" in t:
    print("already present")
    sys.exit(0)

FUNC = r'''
def type_code(desc: str) -> str:
    """A short readable code for a field type: I -> i, [B -> Ab, Lfoo; -> foo."""
    arrays = len(desc) - len(desc.lstrip("["))
    base = desc[arrays:]
    code = base[1:-1].rsplit("/", 1)[-1] if base.startswith("L") else base.lower()
    return "A" * arrays + code


def auto_names(classes: Path, javap: Path) -> list[str]:
    """Rename map lines for members the obfuscator made Java-illegal.

    Bytecode may give several fields of one class the same name (told apart by type), and several
    methods the same name and parameters (told apart by return type). Java source cannot; each such
    member gets the name plus its type code, keyed by descriptor (tools/renamer/ChRenamer.java).
    """
    import re
    from collections import defaultdict
    lines = []
    for c in sorted(classes.rglob("*.class")):
        name = c.relative_to(classes).with_suffix("").as_posix()
        out = subprocess.run([str(javap), "-p", "-s", "-cp", str(classes), name.replace("/", ".")],
                             capture_output=True, text=True, check=True).stdout.splitlines()
        fields, methods = defaultdict(list), defaultdict(list)
        pending = None
        for line in out:
            m = re.match(r"^  (?:[\w$.\[\]<>, ]+ )?([\w$]+)(\(.*\))?(?: throws .*)?;$", line)
            if m:
                pending = (m.group(1), m.group(2) is not None)
                continue
            m = re.match(r"^    descriptor: (\S+)$", line)
            if m and pending:
                member, is_method = pending
                if is_method:
                    d = m.group(1)
                    methods[(member, d[:d.index(")") + 1])].append(d)
                else:
                    fields[member].append(m.group(1))
                pending = None
        simple = name.rsplit("/", 1)[-1]
        for member, descs in fields.items():
            if len(descs) > 1:
                lines += [f"field {simple}.{member}:{d} {member}_{type_code(d)}" for d in descs]
        for (member, params), descs in methods.items():
            if len(descs) > 1:
                lines += [f"method {simple}.{member}{d} {member}_{type_code(d[d.index(')') + 1:])}" for d in descs]
    return lines

'''
anchor = "def run(cmd, **kw):"
t = t.replace(anchor, FUNC.lstrip("\n") + "\n" + anchor, 1)
old = '''        run([java, f"-Dch.map={names}", "-cp", f"{VINEFLOWER}{sep}{tool}",'''
new = '''        javap = java.with_name("javap.exe" if java.suffix == ".exe" else "javap")
        merged = tmp / "names.map"
        auto = auto_names(classes, javap)
        merged.write_text(names.read_text(encoding="utf-8") + "\\n# automatic (build_reference.auto_names)\\n" + "\\n".join(auto) + "\\n", encoding="utf-8")
        if auto:
            print(f"renamed {len(auto)} same-named members by type", flush=True)
        run([java, f"-Dch.map={merged}", "-cp", f"{VINEFLOWER}{sep}{tool}",'''
assert old in t
t = t.replace(old, new)
p.write_text(t, encoding="utf-8")
print("auto names added to", p)
