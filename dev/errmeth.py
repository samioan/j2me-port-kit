import sys, re
from pathlib import Path
from collections import OrderedDict
meth = OrderedDict()
cache = {}
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.match(r'(.*?\.java):(\d+): error: (.*)', line.strip())
    if not m: continue
    f, n = m.group(1), int(m.group(2))
    src = cache.setdefault(f, Path(f).read_text(encoding="utf-8").splitlines())
    i = n - 1
    while i > 0 and not re.match(r'^   \S.*\) (throws [\w, ]+ )?\{$', src[i]): i -= 1
    key = (Path(f).name, i + 1, src[i].strip())
    meth.setdefault(key, []).append((n, m.group(3)))
for k, v in meth.items(): print(k[0], k[1], k[2][:100], len(v))
print(len(meth), "methods")
