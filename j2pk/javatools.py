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


# Sporeflower (https://github.com/hourianto/sporeflower): a native decompiler, one archive per platform,
# provisioned on first use by a port with "decompiler": "sporeflower" (sporeflower()).
SPOREFLOWER_VERSION = "v2026.11.10.47.1"
SPOREFLOWER_ARCHIVES = {  # (platform, machine) -> (asset, SHA-256)
    ("win32", "x86_64"): ("sporeflower-windows-x86_64.zip", "1ac781b4928f1881a53c9520821149288b1ebbd7b403234fd828934078edc6b7"),
    ("linux", "x86_64"): ("sporeflower-linux-x86_64.tar.gz", "ac7c19ef17520217f5c8805e7b0ce63a913acb7055d1a79a2deea42d04b51cd5"),
    ("linux", "arm64"): ("sporeflower-linux-arm64.tar.gz", "55926b9175e12ad5f8ec4cd7f96f0921a6f0362bfcb95e9d64cd3f174fa25d15"),
    ("darwin", "x86_64"): ("sporeflower-macos-x86_64.tar.gz", "45a4340f1a0edc11b7395a50b50bb1c24cd71943e08c1fe71bcd80e8fc074617"),
    ("darwin", "arm64"): ("sporeflower-macos-arm64.tar.gz", "d895f7fd78b177046da317ae22945c67eae7e4f4e34e829fa87060741a4f7fab"),
}


def cache() -> Path:
    env = os.environ.get("J2PK_TOOLS")
    base = Path(env) if env else Path(os.environ.get("LOCALAPPDATA", Path.home())) / "j2pk" / "tools"
    return base


def vineflower() -> Path:
    return cache() / "vineflower.jar"


def sporeflower() -> Path:
    """The pinned Sporeflower executable, downloaded and checked against its SHA-256 on first use."""
    import platform
    import tarfile
    import zipfile
    machine = {"amd64": "x86_64", "x86_64": "x86_64", "arm64": "arm64", "aarch64": "arm64"}.get(platform.machine().lower(), "")
    plat = "win32" if sys.platform == "win32" else "darwin" if sys.platform == "darwin" else "linux"
    if (plat, machine) not in SPOREFLOWER_ARCHIVES:
        raise SystemExit(f"no Sporeflower build for {plat} {platform.machine()}; use \"decompiler\": \"vineflower\"")
    asset, digest = SPOREFLOWER_ARCHIVES[(plat, machine)]
    home = cache() / f"sporeflower-{SPOREFLOWER_VERSION}"
    exe = home / ("sporeflower.exe" if plat == "win32" else "sporeflower")
    if exe.is_file():
        return exe
    archive = cache() / asset
    if not _valid(archive, digest):
        url = f"https://github.com/hourianto/sporeflower/releases/download/{SPOREFLOWER_VERSION}/{asset}"
        print(f"downloading Sporeflower {SPOREFLOWER_VERSION} ({asset})", flush=True)
        with urllib.request.urlopen(url, timeout=300) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise SystemExit(f"{asset} download checksum mismatch")
        archive.parent.mkdir(parents=True, exist_ok=True)
        archive.write_bytes(data)
    home.mkdir(parents=True, exist_ok=True)
    if asset.endswith(".zip"):
        with zipfile.ZipFile(archive) as z:
            z.extractall(home)
    else:
        with tarfile.open(archive) as t:
            t.extractall(home, filter="data")
    found = next((p for p in home.rglob(exe.name) if p.is_file()), None)
    if found is None:
        raise SystemExit(f"{asset} has no {exe.name}")
    if found != exe:
        shutil.move(str(found), exe)
    if plat != "win32":
        exe.chmod(0o755)
    return exe


def asm() -> list[Path]:
    """ASM (core, tree, analysis, commons): the bytecode library of kit/java/PrepareClasses.java."""
    return [cache() / n for n in PINS if n.startswith("asm/")]


# API stubs the kit writes itself (kit/java/stubs/<name>/, signatures only), built on first use into the
# same cache folder as the pinned ones: port.json "stubs" names them like the others.
KIT_STUBS = {"jsr184.jar": "jsr184", "mascot3.jar": "mascot3"}  # M3G (JSR-184), Mascot Capsule v3


def _kit_stub(name: str) -> Path:
    """Build kit/java/stubs/<dir> into the cache when the jar is missing or older than a source."""
    import tempfile
    import zipfile
    src = Path(__file__).resolve().parent.parent / "java" / "stubs" / KIT_STUBS[name]
    dest = cache() / "midp-stubs" / name
    sources = sorted(src.rglob("*.java"))
    if dest.is_file() and all(p.stat().st_mtime <= dest.stat().st_mtime for p in sources):
        return dest
    base = [cache() / "midp-stubs" / n for n in ("cldcapi11.jar", "midpapi20.jar")]
    sep = ";" if sys.platform == "win32" else ":"
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([str(jdk_tool("javac")), "-nowarn", "-proc:none", "-encoding", "UTF-8", "--release", "8",
                        "-cp", sep.join(map(str, base)), "-d", tmp, *map(str, sources)], check=True)
        dest.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(dest, "w", zipfile.ZIP_DEFLATED) as z:
            for f in sorted(Path(tmp).rglob("*.class")):
                z.write(f, f.relative_to(tmp).as_posix())
    return dest


def stubs(names) -> list[Path]:
    return [_kit_stub(n) if n in KIT_STUBS else cache() / "midp-stubs" / n for n in names]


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
