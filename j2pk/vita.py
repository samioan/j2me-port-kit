"""j2pk vita: build the PS Vita port (the SDL2 host on VitaSDK) as a VPK.

    j2pk vita                     <id>/port/dist/<exe>.vpk (build in <id>/port/build-vita)
    j2pk vita --with-jar          put roms/<jar> in the VPK as game.jar (a personal build for your own
                                  console; never share it: the game is not ours to distribute)
    j2pk vita --font FILE         the TTF the VPK carries (default: <id>/port/vita/font.ttf, else the
                                  build machine's DejaVu Sans)

Needs VitaSDK (https://vitasdk.org) with $VITASDK set, and its SDL2 and FreeType packages
(vdpm sdl2 freetype; vdpm is in $VITASDK/bin). VitaSDK runs on Linux and macOS; on Windows this
command runs itself inside WSL. Translate first.

Without --with-jar the player copies their JAR to ux0:data/<folder>/ (any name ending in .jar);
settings.ini and the saves are kept there too. The title id is port.json "vita_title_id" (four
capitals and five digits), default derived from the id. LiveArea images: <id>/port/vita/sce_sys/
(icon0.png 128x128, livearea/contents/bg.png 840x500 and startup.png 280x158, template.xml), as
8-bit indexed PNGs; without them the bubble has the default icon.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

from .desktop import cmake_build, via_wsl


def main(port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk vita", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--with-jar", action="store_true")
    ap.add_argument("--font", default="")
    ap.add_argument("--debug", action="store_true")
    a = ap.parse_args(argv)
    if sys.platform == "win32":
        return via_wsl(port, "vita", argv)
    sdk = os.environ.get("VITASDK", "")
    toolchain = Path(sdk) / "share" / "vita.toolchain.cmake"
    if not sdk or not toolchain.is_file():
        print("VitaSDK not found: install it (https://vitasdk.org), set VITASDK, then: vdpm sdl2 freetype")
        return 2
    if not any(port.gen.glob("*.cpp")):
        print("no generated sources: run j2pk translate first")
        return 2
    extra = [f"-DCMAKE_TOOLCHAIN_FILE={toolchain}"]
    jar = ""
    if a.with_jar:
        if not port.jar_path.is_file():
            print(f"--with-jar: {port.jar_path} not found")
            return 2
        jar = str(port.jar_path)
        print(f"bundling {port.jar_path.name} (personal build: do not share this VPK)")
    extra.append(f"-DJ2ME_VITA_JAR={jar}")
    if a.font:
        extra.append(f"-DJ2ME_VITA_FONT={Path(a.font).resolve()}")
    src = port.game / "port"
    build = src / "build-vita"
    r = cmake_build(src, build, "Debug" if a.debug else "Release", extra)
    if r != 0:
        return r
    exe = port.exe or port.id
    vpk = build / f"{exe}.vpk"
    if not vpk.is_file():
        print("the build produced no VPK")
        return 1
    dist = src / "dist"
    dist.mkdir(parents=True, exist_ok=True)
    out = dist / f"{exe}{'-with-jar' if a.with_jar else ''}.vpk"
    shutil.copyfile(vpk, out)
    print(f"VPK: {out}")
    return 0
