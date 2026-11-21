# Port status: @@TITLE@@

The one file that says where this port stands. Update it at the end of every session: the phase,
the last `j2pk verify` result, what is open. An agent starting work reads this first.

- Created: @@DATE@@ by `j2pk new` from `@@JAR@@` (SHA-256 `@@SHA256@@`).
- MIDlet `@@MIDLET@@`, canvas `@@CANVAS@@`, screen @@BASE_W@@x@@BASE_H@@.

## Phase

1. [ ] Reference: `j2pk reference` compiles with 0 errors; `j2pk narrowing` 0 new findings.
2. [ ] Names: the main classes renamed in `@@ID@@/docs/names.map` (canvas, MIDlet, sprites, sound).
3. [ ] Oracle: `port.json` oracle block complete (state field, threads model), `tools/scenarios.py`
       reaches gameplay; `j2pk oracle` identical on the vanilla build.
4. [ ] Glue: `engine_glue.cpp` TODOs done; the game plays in `@@EXE@@.exe`.
5. [ ] Desktop: widescreen patches, controls (`game_input.h`, optional input buffer), options menu
       (pages from `PortNative.pageCount()`); oracle still identical.
6. [ ] Release: launcher art, README, `build_dist.bat` passes, CI green.

## TODO left by `j2pk new`

- `port.json` oracle.state: the canvas's static int state field (find it with `j2pk outline`).
- `port.json` emit: drop classes that are not game code (libraries, the IGP/ads loader if unused).
- `game_host.h`: kNativeFps (the game's frame time), kPlatform, requiredDataFiles (only what the
  engine opens).
- `game_input.h`: the game's controls.
- `engine_glue.cpp`: font sizes, which Runnables exist (config.run), inGameplay().
- `tools/scenarios.py`: a boot sequence that reaches gameplay.
- `launcher/assets/`: real banner and icon (the generated ones are placeholders).
- Linux / macOS / PS Vita (optional, kit/docs/references/linux-macos-vita.md): `j2pk desktop`,
  `j2pk vita`; port.json `vita_title_id` and `<id>/port/vita/sce_sys` LiveArea images before sharing a VPK.
- Android (optional, kit/docs/references/android.md): `j2pk android`; the touch buttons
  (`game_input.h` GAME_TOUCH_BUTTONS); `android/app/build.gradle` applicationId and release key.

## Last verify

<!-- j2pk:verify -->
(none yet)
<!-- /j2pk:verify -->
