import os, difflib, sys
FS = r"C:\Users\Admin\Desktop\Projects\pop-fs-remastered"
SV = sys.argv[1]
def rd(p):
    try: return open(p, encoding="utf-8", errors="replace").read().splitlines()
    except Exception: return None
def r(a, b):
    if a is None or b is None: return "  -  "
    if a == b: return " ==  "
    return f"{difflib.SequenceMatcher(None, a, b, autojunk=False).ratio()*100:4.0f}%"
targets = {
 "sod": (os.path.join(SV,"soul-of-darkness-remastered"), "soul/port/engine", "soul/port/launcher", "tools"),
 "gow": (os.path.join(SV,"gow-betrayal-remastered"), "betrayal/port/src", "betrayal/port/src/launcher", "tools"),
 "chm": (os.path.join(SV,"rac-j2me-remastered"), "clonehome/port/src", "clonehome/port/src/launcher", "tools"),
 "gm":  (os.path.join(SV,"rac-j2me-remastered"), "goingmobile/port/src", "goingmobile/port/src/launcher", "tools"),
 "obl": (os.path.join(SV,"tes-travels-remastered"), "oblivion/port/src", "oblivion/port/src/launcher", "tools"),
 "skey":(os.path.join(SV,"shadowkey-remastered"), "port/src/engine", "port/src/launcher", "tools"),
}
eng = ["jrt.h","jrt.cpp","midp.h","midp.cpp","host_win32.cpp","engine_check.cpp","engine_glue.cpp","host_midi.cpp","inflate.cpp","host_util.cpp"]
lau = ["launcher_main.cpp","update_check.cpp","updater.cpp","zip_reader.cpp","launcher_config.cpp","banner.cpp","jar_install.cpp","install.cpp"]
too = ["ChRenamer.java","J2Cpp.java","decompile.py","outline.py","build_reference.py","check_engine.py","check_narrowing.py","gen_port.py","bootstrap.py","EngineOracle.java","java2cpp.py"]
def find(root, sub, name):
    base = os.path.join(root, sub)
    for d, _, fs in os.walk(base):
        if name in fs: return os.path.join(d, name)
    return None
def fsfind(name):
    for d,_,fs in os.walk(FS):
        if ".git" in d or "\gen" in d: continue
        if name in fs: return os.path.join(d,name)
print("file".ljust(20), " ".join(k.rjust(5) for k in targets))
for group, names, idx in (("engine", eng, 1), ("launcher", lau, 2), ("tools", too, 3)):
    print("--", group)
    for n in names:
        a = rd(fsfind(n)) if fsfind(n) else None
        cells = []
        for k,t in targets.items():
            p = find(t[0], t[idx], n)
            if p is None: p = find(t[0], "tools", n)
            cells.append(r(rd(p) if p else None, a) if a else ("there" if p else "  -  "))
        print(n.ljust(20), " ".join(c.rjust(5) for c in cells))
