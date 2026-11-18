"""Print the byte/short/char locals (and their compound assignments) of a method.
usage: narrow_locals.py <file.java> "<method first line, stripped>"..."""
import re
import sys
from pathlib import Path

lines = Path(sys.argv[1]).read_text(encoding="utf-8").split("\n")
for sig in sys.argv[2:]:
    starts = [i for i, l in enumerate(lines) if l.strip() == sig.strip() and l.startswith("   ") and not l.startswith("    ")]
    print(f"== {sig} ({len(starts)} match)")
    for s in starts:
        e = s + 1
        while e < len(lines) and lines[e] != "   }":
            e += 1
        body = lines[s:e]
        names = {}
        for k, l in enumerate(body):
            for m in re.finditer(r"\b(byte|short|char) (var\d+)\b", l):
                names[m.group(2)] = m.group(1)
                print(f"  {s + k + 1}: decl {m.group(1)} {m.group(2)}: {l.strip()[:110]}")
        for k, l in enumerate(body):
            for v in names:
                if re.search(rf"\b{v}\s*(\+=|-=|\+\+|--|<<=|>>=|\|=|&=|\^=|\*=)|(\+\+|--){v}\b", l):
                    print(f"  {s + k + 1}: ops  {v}: {l.strip()[:110]}")
