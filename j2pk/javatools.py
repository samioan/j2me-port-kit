"""Java 17+, Vineflower and the MIDP API stubs.

The pinned tool JARs live in one per-user cache, %LOCALAPPDATA%\\j2pk\\tools (or $J2PK_TOOLS), shared
by every port. `j2pk bootstrap` fills it from copies in sibling projects (tools/<name>) or, for
Vineflower only, from its release download; every file is checked against its SHA-256 pin. The API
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
}
VINEFLOWER_URL = "https://github.com/Vineflower/vineflower/releases/download/1.12.0/vineflower-1.12.0.jar"


def cache() -> Path:
    env = os.environ.get("J2PK_TOOLS")
    base = Path(env) if env else Path(os.environ.get("LOCALAPPDATA", Path.home())) / "j2pk" / "tools"
    return base


def vineflower() -> Path:
    return cache() / "vineflower.jar"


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
            if name != "vineflower.jar":
                raise SystemExit(f"provide {dest}: the MIDP/CLDC/Nokia API stub with SHA-256 {digest}")
            with urllib.request.urlopen(VINEFLOWER_URL, timeout=120) as response:
                data = response.read()
            if hashlib.sha256(data).hexdigest() != digest:
                raise SystemExit("Vineflower download checksum mismatch")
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
