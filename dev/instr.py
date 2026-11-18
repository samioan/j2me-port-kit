"""Instrument a copy of the FS reference Engine.I with value logging (debug only)."""
import shutil
from pathlib import Path

here = Path(__file__).resolve().parent
src = Path(r"C:/Users/Admin/Desktop/Projects/pop-fs-remastered/fs/src")
dst = here / "fsdbg" / "fs" / "src"
shutil.rmtree(here / "fsdbg", ignore_errors=True)
shutil.copytree(src, dst)
log = (here / "dbgI.txt").as_posix()
p = dst / "Engine.java"
t = p.read_text(encoding="utf-8")
w = 'java.io.FileWriter w = new java.io.FileWriter("' + log + '", true); '
t = t.replace("   private static void I() {\n", """   private static void I() {
      try { I0(); } catch (RuntimeException e) {
         try { """ + w + """java.io.StringWriter sw = new java.io.StringWriter(); e.printStackTrace(new java.io.PrintWriter(sw)); w.write("EXC " + dt + " " + sw + "\\n"); w.close(); } catch (Exception x) {}
         throw e;
      }
   }

   private static void I0() {
""", 1)
old = """                  if (var15 >= 0) {
                     if (var11 == 1) {"""
assert t.count(old) == 1
t = t.replace(old, """                  try { """ + w + """w.write("I " + dt + " " + var1 + " " + var7 + " t6=" + var6 + " t17=" + var17 + " k15=" + var15 + " k16=" + var16 + " op11=" + var11 + " n18=" + var18 + " p61=" + var61 + "\\n"); w.close(); } catch (Exception x) {}
""" + old)
p.write_text(t, encoding="utf-8")
print("instrumented")
