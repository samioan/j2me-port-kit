# @@TITLE@@ (Windows port)

The J2ME game's own code translated to native C++, with widescreen, smooth frame rates, keyboard
and gamepad. You need your own copy of the game: @@BUILD@@ (`@@JAR@@`).

**Status:** in progress, see [PORT_STATUS.md](PORT_STATUS.md).

<!-- j2pk:evidence -->
(No oracle result yet: `j2pk verify`, then `j2pk docs`, fill this in.)
<!-- /j2pk:evidence -->

## Playing

Download a release, unzip it, run **@@SHORT@@.exe** and point it at your `.jar`.

## Building

Windows, Visual Studio 2022 or later with the C++ tools, Ninja, Python 3.10+ and Java 17+.

    git clone --recurse-submodules <this repo>
    .\setup.ps1 -Jar path\to\@@JAR@@

`setup.ps1` provisions the pinned tools, rebuilds the reference Java from your JAR, translates it,
builds Release and runs the equivalence oracle. Without a JAR, `@@ID@@\port\build.bat` still builds
everything from the tracked sources. See [AGENTS.md](AGENTS.md) for the workflow.

*@@TITLE@@* belongs to its rights holders; this project is not affiliated with or endorsed by them.
See [NOTICE.md](NOTICE.md).
