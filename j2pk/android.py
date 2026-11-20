"""j2pk android: build the Android port (<id>/android, a Gradle project) and optionally install it.

    j2pk android                  debug APK
    j2pk android --release        release APK (signed with the debug key until build.gradle has yours)
    j2pk android --install        and install it on the connected device (adb)
    j2pk android --with-jar       put roms/<jar> in the APK (a personal build for your own devices;
                                  never share it: the game is not ours to distribute)

Needs the Android SDK with the NDK and CMake (Android Studio's SDK Manager, or sdkmanager
"ndk;27.2.12479018" "cmake;3.22.1"), found through ANDROID_HOME, ANDROID_SDK_ROOT or the default
%LOCALAPPDATA%\\Android\\Sdk; Gradle: <id>/android/gradlew if the project has a wrapper, else
`gradle` on PATH, else a Gradle unpacked beside the SDK (%LOCALAPPDATA%\\Android\\gradle-X.Y); and a
JDK 17+ (JAVA_HOME if it is one, else Android Studio's or an installed JDK; PATH's java may be older). Translate first: the
native library is built from <id>/port/gen, the same sources as the Windows build.

The APK is copied to <id>/port/dist/<exe>-<variant>.apk.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path


def find_sdk() -> Path | None:
    for var in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        if os.environ.get(var) and Path(os.environ[var]).is_dir():
            return Path(os.environ[var])
    local = Path(os.environ.get("LOCALAPPDATA", "")) / "Android" / "Sdk"
    if local.is_dir():
        return local
    home = Path.home() / "Android" / "Sdk"
    return home if home.is_dir() else None


def find_gradle(sdk: Path) -> str:
    """A Gradle unpacked beside the SDK (<sdk>/../gradle-X.Y/bin), newest first."""
    name = "gradle.bat" if sys.platform == "win32" else "gradle"
    for d in sorted(sdk.parent.glob("gradle-*"), reverse=True):
        if (d / "bin" / name).is_file():
            return str(d / "bin" / name)
    return ""


def java_major(home: Path) -> int:
    release = home / "release"
    if release.is_file():
        for line in release.read_text(errors="replace").splitlines():
            if line.startswith("JAVA_VERSION="):
                v = line.split("=", 1)[1].strip('"')
                return int(v.split(".")[1] if v.startswith("1.") else v.split(".")[0])
    return 0


def find_jdk() -> Path | None:
    """JAVA_HOME if it is 17+, else Android Studio's runtime or an installed JDK 17+."""
    if os.environ.get("JAVA_HOME") and java_major(Path(os.environ["JAVA_HOME"])) >= 17:
        return Path(os.environ["JAVA_HOME"])
    roots = [Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Android" / "Android Studio" / "jbr"]
    for base in ("Eclipse Adoptium", "Java", "Microsoft", "Zulu", "BellSoft"):
        roots += sorted((Path(os.environ.get("ProgramFiles", "C:/Program Files")) / base).glob("*"), reverse=True)
    for r in roots:
        if (r / "bin").is_dir() and java_major(r) >= 17:
            return r
    return None


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk android", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--release", action="store_true")
    ap.add_argument("--install", action="store_true")
    ap.add_argument("--with-jar", action="store_true")
    a = ap.parse_args(argv)

    project = port.game / "android"
    if not (project / "app" / "build.gradle").is_file():
        print(f"no Android project in {project} (j2pk sync adds the template's)")
        return 2
    if not any(port.gen.glob("*.cpp")):
        print("no generated sources: run j2pk translate first")
        return 2
    sdk = find_sdk()
    if sdk is None:
        print("Android SDK not found: install Android Studio (or the command-line tools) and set ANDROID_HOME")
        return 2
    (project / "local.properties").write_text(f"sdk.dir={sdk.as_posix()}\n", encoding="utf-8")

    assets = project / "assets"
    bundled = assets / "game.jar"
    if a.with_jar:
        if not port.jar_path.is_file():
            print(f"--with-jar: {port.jar_path} not found")
            return 2
        assets.mkdir(exist_ok=True)
        shutil.copyfile(port.jar_path, bundled)
        print(f"bundling {port.jar_path.name} (personal build: do not share this APK)")
    elif bundled.exists():
        bundled.unlink()

    wrapper = project / ("gradlew.bat" if sys.platform == "win32" else "gradlew")
    gradle = [str(wrapper)] if wrapper.is_file() else [shutil.which("gradle") or find_gradle(sdk)]
    if not gradle[0]:
        print("Gradle not found: run `gradle wrapper` in the Android project once, or open it in Android Studio")
        return 2
    env = dict(os.environ)
    jdk = find_jdk()
    if jdk:
        env["JAVA_HOME"] = str(jdk)  # the Android Gradle plugin needs Java 17+, PATH's java may be older
    variant = "release" if a.release else "debug"
    task = "assembleRelease" if a.release else "assembleDebug"
    r = subprocess.run([*gradle, "--no-daemon", task], cwd=project, env=env, shell=sys.platform == "win32")
    if r.returncode != 0:
        return r.returncode
    apks = sorted((project / "app" / "build" / "outputs" / "apk" / variant).glob("*.apk"))
    if not apks:
        print("the build produced no APK")
        return 1
    dist = port.game / "port" / "dist"
    dist.mkdir(parents=True, exist_ok=True)
    out = dist / f"{port.exe or port.id}-{variant}{'-with-jar' if a.with_jar else ''}.apk"
    shutil.copyfile(apks[-1], out)
    print(f"APK: {out}")
    if a.install:
        adb = sdk / "platform-tools" / ("adb.exe" if sys.platform == "win32" else "adb")
        return subprocess.run([str(adb), "install", "-r", str(out)]).returncode
    return 0
