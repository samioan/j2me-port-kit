"""Java 17+, Vineflower and the MIDP API stubs.

The pinned tool JARs live in one per-user cache, %LOCALAPPDATA%\\j2pk\\tools (or $J2PK_TOOLS), shared
by every port. `j2pk bootstrap` fills it from copies in sibling projects (tools/<name>) or, for
Vineflower and ASM, from their release downloads; every file is checked against its SHA-256 pin. The API
stubs are compile-time API definitions, not an emulator, and have no download.
"""
import hashlib
import os
import re
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

PINS = {
    "vineflower.jar": "1dfcfe974395734fa467ce620661c7623d05ba83670de0529b1fbd63ff548b9d",
    "midp-stubs/cldcapi11.jar": "f86f41bfb4097e4bd9cdfeca528960f6977cbda0f5785342adef9909a6a3baef",
    "midp-stubs/midpapi20.jar": "b7f6ed5e0344c7000643ecc114e6edff3587e8e77face546af0e12ffd6dbe826",
    "midp-stubs/nokiaui.jar": "f2ed0f8526a5788091d1fd97d4e474c2ff777a1d94fade8f8396c9e5931ea9a8",
    "asm/asm-9.7.1.jar": "8cadd43ac5eb6d09de05faecca38b917a040bb9139c7edeb4cc81c740b713281",
    "asm/asm-tree-9.7.1.jar": "9929881f59eb6b840e86d54570c77b59ce721d104e6dfd7a40978991c2d3b41f",
    "asm/asm-analysis-9.7.1.jar": "85b29371884ba31bb76edf22323c2c24e172c3267a67152eba3d1ccc2e041ef2",
    "asm/asm-commons-9.7.1.jar": "9a579b54d292ad9be171d4313fd4739c635592c2b5ac3a459bbd1049cddec6a0",
}
VINEFLOWER_URL = "https://github.com/Vineflower/vineflower/releases/download/1.12.0/vineflower-1.12.0.jar"
MAVEN_ASM = "https://repo1.maven.org/maven2/org/ow2/asm/{a}/9.7.1/{a}-9.7.1.jar"
DOWNLOADS = {"vineflower.jar": VINEFLOWER_URL,
             **{f"asm/{a}-9.7.1.jar": MAVEN_ASM.format(a=a) for a in ("asm", "asm-tree", "asm-analysis", "asm-commons")}}


def cache() -> Path:
    env = os.environ.get("J2PK_TOOLS")
    base = Path(env) if env else Path(os.environ.get("LOCALAPPDATA", Path.home())) / "j2pk" / "tools"
    return base


def vineflower() -> Path:
    return cache() / "vineflower.jar"


def asm() -> list[Path]:
    """ASM (core, tree, analysis, commons): the bytecode library of kit/java/PrepareClasses.java."""
    return [cache() / n for n in PINS if n.startswith("asm/")]


def stubs(names) -> list[Path]:
    return [cache() / "midp-stubs" / n for n in names]


def classpath(names) -> str:
    sep = ";" if sys.platform == "win32" else ":"
    return sep.join(str(p) for p in stubs(names))


def _valid(path: Path, digest: str) -> bool:
    return path.is_file() and hashlib.sha256(path.read_bytes()).hexdigest() == digest


def bootstrap(root: Path) -> None:
    """Provision every pinned tool into the cache (from the repo, its siblings, or a download)."""
    for name, digest in PINS.items():
        dest = cache() / name
        if _valid(dest, digest):
            print(f"OK {name}")
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        candidates = [root / "tools" / name] + [d / "tools" / name for d in sorted(root.parent.iterdir()) if d.is_dir()]
        for source in candidates:
            if _valid(source, digest):
                shutil.copy2(source, dest)
                print(f"OK {name} (from {source.parent.parent.name})")
                break
        else:
            if name not in DOWNLOADS:
                raise SystemExit(f"provide {dest}: the MIDP/CLDC/Nokia API stub with SHA-256 {digest}")
            with urllib.request.urlopen(DOWNLOADS[name], timeout=120) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != digest:
                raise SystemExit(f"{name} download checksum mismatch")
            dest.write_bytes(data)
            print(f"OK {name} (downloaded)")
    print(f"Java 17+: {find_java()}")


def _java_major(exe: str) -> int:
    try:
        out = subprocess.run([exe, "-version"], capture_output=True, text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return 0
    m = re.search(r'version "([^"]+)"', out.stderr + out.stdout)
    if not m:
        return 0
    parts = m.group(1).split(".")
    if parts[0] == "1":
        return int(parts[1]) if len(parts) > 1 else 0
    return int(parts[0])


_JAVA = None


def find_java() -> str:
    """A Java 17+ executable: $JAVA_HOME, then PATH, then installed Temurin JDKs."""
    global _JAVA
    if _JAVA:
        return _JAVA
    candidates = []
    if os.environ.get("JAVA_HOME"):
        candidates.append(str(Path(os.environ["JAVA_HOME"]) / "bin" / "java.exe"))
    candidates.append("java")
    adoptium = Path("C:/Program Files/Eclipse Adoptium")
    if adoptium.exists():
        candidates += sorted(str(p) for p in adoptium.glob("jdk-*/bin/java.exe"))
    for exe in candidates:
        if _java_major(exe) >= 17:
            _JAVA = exe
            return exe
    raise SystemExit("no Java 17+ found (tried $JAVA_HOME, PATH, installed Temurin JDKs); see https://adoptium.net/")


def jdk_tool(name: str) -> Path:
    java = Path(find_java())
    return java.with_name(name + (".exe" if java.suffix == ".exe" else ""))
