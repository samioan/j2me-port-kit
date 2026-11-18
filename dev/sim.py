import sys, os, difflib, hashlib
root = r"C:\Users\Admin\Desktop\Projects"
repos = {"sot":"pop-sot-remastered","ww":"pop-ww-remastered","tt":"pop-tt-remastered","fs":"pop-fs-remastered"}
S = sys.argv[1]
files = set()
for k,r in repos.items():
    for l in open(os.path.join(S, r+".files")): files.add(l.strip())
def path(k, f): return os.path.join(root, repos[k], f.replace("G/", k+"/"))
def rd(p):
    try: return open(p, encoding="utf-8", errors="replace").read().splitlines()
    except Exception: return None
for f in sorted(files):
    txt = {k: rd(path(k,f)) for k in repos}
    base = txt["fs"]
    cells = []
    for k in ["sot","ww","tt"]:
        t = txt[k]
        if t is None or base is None: cells.append("  -  "); continue
        if t == base: cells.append(" ==  "); continue
        sm = difflib.SequenceMatcher(None, t, base, autojunk=False)
        cells.append(f"{sm.ratio()*100:4.0f}%")
    n = len(base) if base else 0
    print(f"{f:75s} {n:6d} " + " ".join(cells))
