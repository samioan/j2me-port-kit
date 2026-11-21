"""j2pk desktop: build the Linux or macOS port (the SDL2 host, kit/host/sdl) and optionally package it.

    j2pk desktop                  Release build in <id>/port/build-linux (or build-macos), and its tests
    j2pk desktop --debug          Debug build
    j2pk desktop --package        and <id>/port/dist/<exe>-linux-x86_64.tar.gz (macOS: <exe>-macos.zip with the .app)
    j2pk desktop --run            and start the game (--jar roms/<jar>)

Builds for the machine it runs on. On Windows it builds the Linux version inside WSL (wsl must have
python3, cmake, a C++17 compiler, SDL2 and FreeType: sudo apt install python3 cmake g++ libsdl2-dev
libfreetype-dev). Needs SDL2 2.0.10+ and FreeType: Linux `apt install libsdl2-dev libfreetype-dev`
(Fedora: SDL2-devel freetype-devel; Arch: sdl2 freetype2), macOS `brew install cmake sdl2 freetype`.
Translate first: the engine is built from <id>/port/gen, the same sources as the Windows build.

The game finds the JAR beside itself, in its user folder (~/.local/share/<folder>, macOS
~/Library/Application Support/<folder>), or asks with a file chooser (zenity/kdialog, the Finder).
Packages carry no game data. On macOS --package bundles the Homebrew dylibs into the .app with
dylibbundler when it is installed (brew install dylibbundler); without it the .app needs Homebrew's
SDL2 and FreeType on the player's machine.
"""
import argparse
import os
import platform
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path


def wsl_path(p: Path) -> str:
    p = p.resolve()
    drive = p.drive.rstrip(":").lower()
    return f"/mnt/{drive}" + p.as_posix()[len(p.drive):]


def via_wsl(port, command: str, argv) -> int:
    """Re-runs this j2pk command inside WSL (Linux toolchains on a Windows machine)."""
    if not shutil.which("wsl"):
        print(f"j2pk {command} builds on Linux or macOS; on Windows it needs WSL (wsl --install)")
        return 2
    kit = wsl_path(Path(__file__).resolve().parent.parent / "j2pk.py")
    args = " ".join(f"'{a}'" for a in argv)
    script = f"cd '{wsl_path(port.root)}' && python3 '{kit}' {command} {args}"
    print(f"(WSL) {script}")
    return subprocess.run(["wsl", "--", "bash", "-lc", script]).returncode


def host_platform() -> str:
    return "macos" if sys.platform == "darwin" else "linux"


def cmake_build(src: Path, build: Path, config: str, extra=()) -> int:
    gen = ["-G", "Ninja"] if shutil.which("ninja") else []
    r = subprocess.run(["cmake", "-S", str(src), "-B", str(build), *gen, f"-DCMAKE_BUILD_TYPE={config}", *extra])
    if r.returncode != 0:
        return r.returncode
    jobs = str(os.cpu_count() or 4)
    return subprocess.run(["cmake", "--build", str(build), "--parallel", jobs]).returncode


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk desktop", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--debug", action="store_true")
    ap.add_argument("--package", action="store_true")
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--no-tests", action="store_true")
    a = ap.parse_args(argv)
    if sys.platform == "win32":
        return via_wsl(port, "desktop", argv)
    if not shutil.which("cmake"):
        print("cmake not found (Linux: apt install cmake; macOS: brew install cmake)")
        return 2
    if not any(port.gen.glob("*.cpp")):
        print("no generated sources: run j2pk translate first")
        return 2
    plat = host_platform()
    src = port.game / "port"
    build = src / f"build-{plat}"
    config = "Debug" if a.debug else "Release"
    r = cmake_build(src, build, config)
    if r != 0:
        return r
    if not a.no_tests:
        r = subprocess.run(["ctest", "--output-on-failure"], cwd=build).returncode
        if r != 0:
            return r
    exe = port.exe or port.id
    if a.package:
        dist = src / "dist"
        stage = build / "stage"
        shutil.rmtree(stage, ignore_errors=True)
        r = subprocess.run(["cmake", "--install", str(build), "--prefix", str(stage)]).returncode
        if r != 0:
            return r
        dist.mkdir(parents=True, exist_ok=True)
        if plat == "macos":
            app = next(stage.glob("*.app"), None)
            if app and shutil.which("dylibbundler"):
                binary = app / "Contents" / "MacOS" / exe
                subprocess.run(["dylibbundler", "-od", "-b", "-x", str(binary), "-d", str(app / "Contents" / "libs"),
                                "-p", "@executable_path/../libs/"], check=False)
            elif app:
                print("dylibbundler not found: the .app uses Homebrew's SDL2 and FreeType (brew install dylibbundler to bundle them)")
            out = dist / f"{exe}-macos-{platform.machine()}"
            shutil.make_archive(str(out), "zip", stage)
            print(f"package: {out}.zip")
        else:
            out = dist / f"{exe}-linux-{platform.machine()}.tar.gz"
            with tarfile.open(out, "w:gz") as tar:
                tar.add(stage, arcname=f"{exe}")
            print(f"package: {out}")
    if a.run:
        binary = build / exe
        if plat == "macos":
            binary = build / f"{exe}.app" / "Contents" / "MacOS" / exe
        args = [str(binary)]
        if port.jar_path.is_file():
            args += ["--jar", str(port.jar_path)]
        return subprocess.run(args).returncode
    print(f"built: {build}")
    return 0
