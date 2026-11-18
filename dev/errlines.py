import sys, re
from pathlib import Path
cache = {}
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.match(r'(.*?\.java):(\d+): error: (.*)', line.strip())
    if not m: continue
    f, n = m.group(1), int(m.group(2))
    src = cache.setdefault(f, Path(f).read_text(encoding="utf-8").splitlines())
    i = n - 1
    while i > 0 and not re.match(r'^   \S.*\) (throws [\w, ]+ )?\{$', src[i]): i -= 1
    print(f"{Path(f).name}:{n} [{src[i].strip()[:60]}] {m.group(3)[:60]}\n      {src[n-1].strip()[:150]}")
