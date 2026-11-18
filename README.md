# j2me-port-kit

Shared toolkit for native Windows ports of J2ME (and other phone) games: the Java-to-C++ translator
and runtime, the Win32 host, the tick-by-tick equivalence oracle, the launcher and release files,
the decompile tools, and the Claude skills that describe how a port is done.

Work in progress. The plan, with every step and its exit check, is `docs/plan.html`.

Contains no game data.

## Layout

| Path | What |
|---|---|
| `j2pk.py`, `j2pk/` | The `j2pk` command: `python kit/j2pk.py help` |
| `runtime/` | The C++ Java/MIDP runtime the translated engine links |
| `host/` | Win32 host pieces |
| `launcher/` | The shared launcher; game strings come from the game's `launcher/game_identity.h` |
| `java/` | `J2Cpp.java` (translator), `ChRenamer.java` (Vineflower rename hook) |
| `oracle/` | `EngineOracle.java` and the no-draw MIDP adapter; the game is described by `port.json`'s `oracle` block |
| `tests/` | The launcher smoke test |
| `dev/` | Debugging tools (see `dev/README.md`) |
