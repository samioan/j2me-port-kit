# j2me-port-kit

Shared toolkit for native Windows ports of J2ME (and other phone) games: the Java-to-C++ translator
and runtime, the Win32 host, the tick-by-tick equivalence oracle, the launcher and release files,
the decompile tools, and the Claude skills that describe how a port is done.

Start a port: `python j2pk.py new ../<repo> --jar GAME.jar --id xx --title "Title" --screen WxH`, then
follow the new repo's `PORT_STATUS.md` and [`docs/PLAYBOOK.md`](docs/PLAYBOOK.md). The same port
builds for Android (`j2pk android`, [`docs/references/android.md`](docs/references/android.md)), and
for Linux, macOS and the PS Vita (`j2pk desktop`, `j2pk vita`,
[`docs/references/linux-macos-vita.md`](docs/references/linux-macos-vita.md)).
`python j2pk.py skills` installs the Claude skill that does this from any folder. The kit's own
plan is `docs/plan.html`.

Contains no game data.

## Layout

| Path | What |
|---|---|
| `j2pk.py`, `j2pk/` | The `j2pk` command: `python kit/j2pk.py help` |
| `runtime/` | The C++ Java/MIDP runtime the translated engine links |
| `host/` | Hosts: the shared core (`host_core`: settings, options pages, input smoothing; `touch_controls`), Win32 (`host_win32`), Android (`android/`), SDL2 for Linux, macOS and PS Vita (`sdl/`, with the `soft_synth` MIDI synthesizer); headless checker, engine API, the game-thread scheduler (`engine_sched`, `fiber`) |
| `android/` | The Android host's Java half (`J2meActivity`, a NativeActivity) |
| `launcher/` | The shared launcher; game strings come from the game's `launcher/game_identity.h` |
| `java/` | `J2Cpp.java` (translator), `ChRenamer.java` (Vineflower rename hook) |
| `oracle/` | `EngineOracle.java` and the no-draw MIDP adapter; the game is described by `port.json`'s `oracle` block |
| `cmake/`, `build/` | `add_j2me_port()` (Windows; Linux, macOS and Vita through `j2me_sdl.cmake`), `add_j2me_android()`; build, package and package-check scripts |
| `templates/game/` | What `j2pk new` renders |
| `docs/`, `skills/` | The playbook; Claude skills |
| `tests/` | The launcher smoke test |
| `dev/` | Debugging tools (see `dev/README.md`) |
