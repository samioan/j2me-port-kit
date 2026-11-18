import sys, re
from pathlib import Path
f, n = sys.argv[1], int(sys.argv[2])
errs = {}
for line in open(sys.argv[3] if len(sys.argv) > 3 else r"C:/Users/Admin/AppData/Local/Temp/claude/9d9e82f1a64a88cf/8b929367-00d6-4efc-88e3-70378f25b235/scratchpad/fserr.txt", encoding="utf-8", errors="replace"):
    m = re.match(r'(.*?\.java):(\d+): error: (.*)', line.strip())
    if m and Path(m.group(1)).name == f: errs.setdefault(int(m.group(2)), []).append(m.group(3))
src = Path("C:/Users/Admin/Desktop/Projects/pop-fs-remastered/fs/src/" + f).read_text(encoding="utf-8").splitlines()
i = n - 1
while True:
    mark = " <<< " + "; ".join(errs[i + 1]) if i + 1 in errs else ""
    print(f"{i+1:6} {src[i]}{mark}")
    if src[i] == "   }" : break
    i += 1
