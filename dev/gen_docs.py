"""SUPERSEDED by `j2pk docs` (sections in the port's own .md files, numbers from evidence.json).
Writes the per-repo documentation of a Prince of Persia port from one JSON description.
usage: gen_docs.py <repo> <json>"""
import json
import sys
from pathlib import Path

repo = Path(sys.argv[1])
c = json.loads(Path(sys.argv[2]).read_text(encoding="utf-8"))
g = c["id"]
W = c["widths"]
widths = ", ".join(str(w) for w in W)
T = c["title"]
L = c["launcher_exe"]
E = c["game_exe"]


def write(rel, text):
    p = repo / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text.lstrip("\n"), encoding="utf-8", newline="\n")


write("README.md", f"""
# {T} Remastered

Decompilation and Windows port of Gameloft's **{T}** for J2ME ({c["year"]}, {c["build"]}).
Follows the approach of `../sod-remastered`, `../tes-travels-decomp`, `../shadowkey-decomp`,
gow-betrayal-remastered and rac-j2me-remastered: recover the Java, verify it against the original
bytecode, then build a native C++17 port with CMake, Ninja and MSVC.

**`{E}` plays the game natively** — the verified reference Java translated to C++ on a small
Java/MIDP runtime, not an emulator — with widescreen, display-rate frame interpolation, keyboard
and XInput gamepad, and a PC options screen inside the game's own menus, drawn in the game's style.
{c["evidence"]} See [{g}/docs/ROADMAP.md]({g}/docs/ROADMAP.md).

```powershell
.\\setup.ps1 -Jar <{c["jar"]}>   # once: tools, reference Java, C++, build, check
python tools/gen_port.py              # regenerate {g}/port/gen after Java or patch changes
.\\{g}\\port\\build_dist.bat             # Release build, tests, package in {g}/port/dist
python tools/check_engine.py          # original bytecode vs. the built engine
.\\{g}\\port\\dist\\{L}   # the launcher
```

`{L}` is the launcher: it shows the banner, takes your JAR (picked, or found next to it), checks
it with the game's SHA-256 and resource rules, keeps a copy in `game\\`, offers a window size or
fullscreen, and starts `bin\\{E}`. It updates the install from this repository's GitHub releases.
{c["options_where"]} covers display, audio, keyboard and gamepad; F1 shows controls, F8 cycles
width (auto, {widths}), F9 frame rate, F10 interpolation, F11 fullscreen. See
[{g}/port/dist_readme.txt]({g}/port/dist_readme.txt).

## Releases

Pushing a tag `vX.Y.Z` runs [.github/workflows/release.yml](.github/workflows/release.yml): it builds
with that version, runs the data-free tests, checks the package and publishes
`{L[:-4]}Remastered-vX.Y.Z-win64.zip`. Installed launchers then offer it as an update (the check
is an unauthenticated GitHub API call, so it only sees releases of a public repository). Local
builds carry a `-dev` version and never offer updates.

## Layout

| Path | Contents |
|---|---|
| `roms/` | The supplied JAR (ignored) |
| `{g}/extracted/` | JAR contents (ignored) |
| `{g}/decompiled/` | Raw Vineflower output (generated) |
| `{g}/src/` | Renamed reference Java with bytecode-verified decompiler fixes (generated) |
| `{g}/docs/` | [ROADMAP.md]({g}/docs/ROADMAP.md), [NATIVE_ENGINE.md]({g}/docs/NATIVE_ENGINE.md), `names.map` |
| `{g}/port/gen/` | The reference Java translated to C++ (generated, tracked) |
| `{g}/port/engine/` | Hand-written Java/MIDP runtime, glue and Win32 host |
| `{g}/port/launcher/` | The launcher (`{L}`) and its original artwork |
| `tools/` | Pipeline and checks; see [tools/README.md](tools/README.md) |

## Pipeline

1. `python tools/build_reference.py` extracts the JAR (SHA-256 checked), decompiles it, renames it
   with `{g}/docs/names.map` (plus automatic names for members the obfuscator made Java-illegal),
   applies the asserting decompiler-artifact fixes and compile-checks `{g}/src`.
   `python tools/check_narrowing.py` must report 0 findings.
2. `python tools/gen_port.py` applies the desktop patches (`tools/port_patches.py`), adds
   `tools/port_java`, and translates the result to `{g}/port/gen` with `tools/j2cpp`.
3. `{g}\\port\\build.bat [Debug|Release]` builds and runs the data-free tests;
   `{g}\\port\\build_dist.bat [version]` packages the Release build (launcher at the top, game in
   `bin\\`).
4. `python tools/check_engine.py` runs the original class files on a JVM and the built engine side
   by side and fails on the first tick whose state differs.

CI builds without any game data.
""")

write("AGENTS.md", f"""
# {T} decompilation and Windows port

Read README.md and {g}/docs/ROADMAP.md first; {g}/docs/NATIVE_ENGINE.md documents the translator,
runtime, game loop, widescreen and interpolation. The supported build is {c["build"]}
(`{c["jar"]}`, SHA-256 {c["sha"][:12]}...). Reference approaches: ../sod-remastered and
../pop-sot-remastered (same pipeline), ../tes-travels-decomp, ../shadowkey-decomp.

- After completing and verifying a roadmap task, check it off in {g}/docs/ROADMAP.md and keep its
  status/remaining lists accurate.
- Keep JARs, extracted/decoded assets, screenshots and tool binaries out of git.
- {g}/decompiled is raw Vineflower output, {g}/src the generated reference Java; both are written by
  tools/build_reference.py. Change {g}/docs/names.map or the asserting entries in
  tools/build_reference.py, then regenerate. Do not edit generated trees.
- Rename only after inspecting call sites. Check decompiler artifacts against the original bytecode
  (tools/check_narrowing.py, tools/bytecode.py).
- The playable game is {E}: {g}/src translated to C++. {g}/port/gen is generated by tools/gen_port.py
  from {g}/src + tools/port_patches.py + tools/port_java.
- {c["loop_rule"]}
- {c["wide_rule"]}
- Desktop changes go in tools/port_patches.py / tools/port_java as exact text with match counts.
  Add no field to the game's classes; every helper must return the original value at width {W[0]}
  with the original menus. python tools/check_engine.py compares that configuration with the
  original class files and must stay identical; run it after touching the translator, runtime,
  patches or port Java.
- The equivalence evidence compares state under fuzzed input, not pixels, and no full playthrough
  is recorded. Keep status statements accurate.
- Releases come only from a pushed tag vX.Y.Z (.github/workflows/release.yml); the launcher updates
  installs from those releases. Its package check expects {L} at the top and bin/{E}; keep
  build_dist.bat, check_dist.ps1 and launcher/game_identity.h in step.

Commands: .\\setup.ps1 [-Jar PATH]; python tools/build_reference.py [--jar PATH];
python tools/check_narrowing.py; python tools/gen_port.py; .\\{g}\\port\\build.bat [Debug|Release];
.\\{g}\\port\\build_dist.bat [version]; python tools/check_engine.py. CI builds without any game data.
""")

write("NOTICE.md", f"""
# Provenance

Prince of Persia is a trademark of Ubisoft. The J2ME game *{T}* and its original code, data and
artwork belong to their respective rights holders, including Ubisoft and Gameloft. This workspace
is an independent reverse-engineering and porting project, not an official release. No rights to
the original game or recovered source are granted by this setup.

The supplied {c["jar"]} is kept in roms/ for the reference workflow. JARs, extracted/decoded assets,
screenshots, analysis output and fetched tool binaries are ignored by git. Raw decompilation and
renamed reference Java follow the sibling projects' tracked-source convention; recovered code
retains its original ownership.

The extraction/decompilation infrastructure, symbol renamer, Java-to-C++ translator, runtime, Win32
host, launcher and VS discovery were adapted from the user's own sibling workspaces
(pop-sot-remastered and sod-remastered, themselves from gow-betrayal, rac-j2me, tes-travels and
shadowkey). No license for that code is inferred or assigned here. Vineflower is Apache-2.0
software; MIDP/CLDC/Nokia stub binaries retain their respective owners' terms.

The launcher's banner and icon ({g}/port/launcher/assets) are original artwork drawn by
tools/make_art.py; they contain nothing from the game or its publishers.

The native build/package contains the launcher, the game executable, its checker, a readme and
this notice only. Players' game data stays separate: the launcher copies the player's own JAR into
the install at run time, and updates never replace it.
""")

write(".github/release_notes_template.md", f"""
<!--
The body of every GitHub release, with {{{{TAG}}}} substituted by .github/workflows/release.yml.
-->
## {T} Remastered {{{{TAG}}}}

A Windows port of Gameloft's *{T}* ({c["year"]}, J2ME, {c["build_short"]}), the original game's own
code translated to native C++, with widescreen, smooth frame rates, keyboard and gamepad.

### Getting it running

1. Download `{L[:-4]}Remastered-{{{{TAG}}}}-win64.zip` below and unzip it anywhere.
2. Run **{L}**.
3. Point it at your own copy of the {c["build_short"]} `.jar`, or put the `.jar` next to `{L}`
   before starting it.
4. Press **Play**.

Installed copies update themselves: the launcher offers each new release.

### This download does not include the game

It cannot: the game belongs to its rights holders. You supply your own copy.

### Notes

- Windows 64-bit. No installer and no Visual C++ redistributable: unzip and run.
- Your JAR is copied into `game\\` beside the launcher. Settings and saves live in
  `%LOCALAPPDATA%\\{L[:-4]}`.
- No complete playthrough has been recorded yet; please report anything that goes wrong.

*Prince of Persia* is a trademark of Ubisoft; the J2ME game was made by Gameloft. This project is
not affiliated with or endorsed by either.
""")

write(f"{g}/port/dist_readme.txt", f"""
{T} - desktop port (unofficial)
{"=" * (len(T) + 31)}

This package contains no game data. You need your own copy of Gameloft's
"{T}" for J2ME (a .jar file).

Which JAR
---------
This port plays {c["build"]}
({c["jar"]}), in English.
    SHA-256 {c["sha"]}

Other builds with the same resource layout are offered with a warning and are
untested.

Starting
--------
1. Run {L} (the launcher).
2. Choose your .jar when it asks -- or put the .jar next to {L} before
   starting it, and the supported build is picked up by itself. The launcher
   checks it and keeps a copy in game\\, so the original can be moved or
   deleted.
3. Pick a window size or fullscreen, and press Play.

The launcher also updates this folder when a new release is published: an
Update button appears beside the version number. Your JAR (game\\), the
launcher's choices (launcher.cfg), settings and saves are never touched.

bin\\{E} is the game itself and can be started directly too (--jar FILE, or a
.jar next to it).

Settings
--------
{c["options_where"]}:
  Display   width (auto, {W[0]} original, {W[1]}, {W[2]}, {W[3]}, {W[4]}), frame rate,
            smooth motion, fullscreen, scaling, fps counter, pause in background
  Audio     volume, mute
  Keyboard  select an action, press Enter, then the new key
  Gamepad   select an action, press Enter, then the new button
Up/Down choose, Left/Right change a value, Enter activates, Back returns.

Default controls
----------------
{c["controls"]}
Phone keypad       0-9 and the numpad still work as the phone's keys

Shortcuts: F1 help, F3 fps counter, F6 mute, F8 width, F9 frame rate,
F10 smooth motion, F11 or Alt+Enter fullscreen.

The game always simulates at its original rate ({c["rate"]}); higher frame
rates only add in-between frames. Width {W[0]} with smooth motion off is the
original presentation.

Files
-----
Settings and the save ({c["save"]}) live in %LOCALAPPDATA%\\{L[:-4]}.
A settings.ini placed next to bin\\{E} takes precedence. Run the game with
--help for command line options.

bin\\{E[:-4]}_check.exe is the project's verification tool; it is not needed to
play.
""")

write(f"{g}/docs/ROADMAP.md", f"""
# {T} roadmap

The current remaining-work list. Update it in place when work lands.

## Target and current status

- **{T}, {c["build"]}**, `roms/{c["jar"]}`, SHA-256 `{c["sha"]}`. {c["code_summary"]}
- `{E}` plays it natively with widescreen, interpolated frame rates, keyboard/gamepad and a PC
  options screen in the game's own menus. Design and limits: [NATIVE_ENGINE.md](NATIVE_ENGINE.md).
- {c["evidence"]}

## Done

{c["done"]}

## Remaining

- [ ] Play the game start to finish on the desktop build (no human playthrough yet), in each
  display mode and at native/60/144 fps.
- [ ] Human check of the PC options flows (rebinding by capture, gamepad page) and of gamepad and
  audio output on real hardware; both were only exercised by unattended runs.
{c["remaining"]}
- [ ] A published release; the launcher's self-update has not been exercised against one.
- [ ] A scripted, replayable playthrough checked against the original.

## Verification

- `python tools/build_reference.py` then `python tools/check_narrowing.py` (0 findings).
- `python tools/gen_port.py`, `{g}\\port\\build.bat`, `{g}\\port\\build_dist.bat` (Release, tests,
  package validation). CI needs no game data.
- `python tools/check_engine.py` after any change to the translator, runtime, port patches or port
  Java; it must stay identical.
- `{E[:-4]}_check --verify-replay --width {W[3]} --options-menu` after touching recording or drawing.
""")

write(f"{g}/docs/NATIVE_ENGINE.md", f"""
# Translated engine: the game as native code

`{E}` runs the original game as native C++. It is not an emulator: the verified reference Java in
`{g}/src` is translated to C++ mechanically and linked against a small runtime.

## Pipeline

```
{g}/src/*.java  (generated reference, unchanged)
   + tools/port_patches.py   asserting desktop patches (exact text, exact match counts)
   + tools/port_java/*.java  PortConfig (wide view), PortMenu (PC options), PortNative (stub)
   -> tools/j2cpp/J2Cpp.java  Java -> C++17, driven by javac's attributed syntax trees
   -> {g}/port/gen/          generated C++ (tracked, do not edit)
{g}/port/engine/   jrt (Java core), midp (Graphics/Image/Font/RMS/Sound/Player), engine_glue, host_win32
```

The translator makes Java semantics explicit (left-to-right evaluation, wrapping arithmetic, masked
shifts, Java exceptions for bounds/null/division and array stores, interned literals, reference
counting) and names methods consistently across inheritance families; see `tools/j2cpp/J2Cpp.java`.
The runtime (`engine/midp.*`) implements the MIDP 1.0/2.0 and Nokia UI slice the Prince of Persia
games use, shared by the four ports.

{c["engine_notes"]}

## Equivalence with the original bytecode

`python tools/check_engine.py` runs the **original class files** on a JVM
(`kit/oracle/EngineOracle.java`, drawing stubbed out by `kit/oracle/adapter/`) and the
built `{E[:-4]}_check.exe` side by side with the same key script, clock and random seed, and after
every tick compares a fingerprint of every static field of the game's classes, the canvas and every
game object held in static fields. The oracle's copies of the original classes have their
`java/lang/System` and `java/lang/Thread` references rewritten to `oracle/OracleSyst` and
`oracle/OracleThread` (constant pool only): the clock and scheduler the native glue implements.

{c["evidence"]}

Limits, stated plainly: it compares state, not pixels; fuzzed input explores the first parts of the
game well and deeper parts only by chance; no playthrough is recorded and replayed.

## Desktop changes

All in `tools/port_patches.py` and `tools/port_java`; no field is added to the game's classes and
every helper returns the original value at width {W[0]} with the original menus.

{c["wide_notes"]}

### Frame rate and interpolation

Presentation is independent of the tick. Draw calls of level frames are recorded and tagged by layer;
in-between frames replay them, starting from the screen as it was before the tick painted (the game
repaints some parts incrementally), with the world layer moved part of the way back to where it was
drawn on the previous tick. {c.get("interp_notes", "The level is blitted from a wrapped scroll buffer, so its blits replay shifted inside their own, unmoved clips together with the buffer's wrapped copies.")}
`{E[:-4]}_check --verify-replay` confirms that replaying at alpha 1 reproduces each tick's frame
exactly.

### Input, saves, data

{c["input_notes"]} The save is the original record store `{c["save"]}` in
`%LOCALAPPDATA%\\{L[:-4]}`. Game data is read from the user's JAR (SHA-256 checked, other builds
with the same layout offered with a warning).
""")
print("docs written for", T)
