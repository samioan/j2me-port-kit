# @@TITLE@@: native Windows port

The J2ME game's own code, decompiled, renamed and translated to C++ on the shared kit
(`kit/`, the j2me-port-kit submodule). The kit's playbook is `kit/docs/PLAYBOOK.md`; read it before
the first change. **Where this port stands is `PORT_STATUS.md`; read it first and keep it current.**

## Rules

- Never commit the JAR or anything extracted from it (`roms/`, `@@ID@@/extracted/`, screenshots).
  The decompiled and translated sources (`@@ID@@/decompiled`, `@@ID@@/src`, `@@ID@@/port/gen`) are
  generated and tracked; never edit them by hand.
- Decompiler artifacts are fixed in `tools/fixes.py` as asserting entries with their bytecode
  evidence (`python kit/j2pk.py bytecode CLASS METHOD`); renames go in `@@ID@@/docs/names.map`.
- Desktop changes (widescreen, options) are `tools/port_patches.py` and `tools/port_java/`. At the
  original width with the original menus every patch must return the original value:
  `python kit/j2pk.py oracle` compares that build with the original class files tick by tick and
  must stay identical.
- Game strings never go in `kit/`. If a kit file needs a game value, add it to `port.json`,
  `@@ID@@/port/engine/game_host.h` or `launcher/game_identity.h` and fix it in the kit repo.
- Run `python kit/j2pk.py verify` before every commit; it prints one line per gate, full logs in
  `@@ID@@/analysis/logs/`. Read a log only when its gate fails.
- Status statements stay accurate: the oracle compares state under scripted input, not pixels.

## Commands

    python kit/j2pk.py help                 every command
    python kit/j2pk.py reference            JAR -> @@ID@@/decompiled -> @@ID@@/src (renamed, fixed, compile-checked)
    python kit/j2pk.py narrowing            narrowing casts / call targets vs the class files
    python kit/j2pk.py narrowing --fix --write   search and write the WIDEN/METHOD_PATCHES entries
    python kit/j2pk.py translate            @@ID@@/src (+ port patches) -> @@ID@@/port/gen
    @@ID@@\port\build.bat [Debug|Release]    native build and data-free tests
    python kit/j2pk.py oracle               original class files vs the built engine
    python kit/j2pk.py oracle --smoke       the same for one seed, 500 ticks: the inner loop
    python kit/j2pk.py verify               all of the above, one line each
    python kit/j2pk.py status               PORT_STATUS phase, next TODO, gate results
    python kit/j2pk.py errors | method C.m  compile errors by method; one method (--bytecode)
    python kit/j2pk.py bisect SEED          oracle divergence: decompile or translation bug, first call
    python kit/j2pk.py sync --check         template changes since j2pk new
    python kit/j2pk.py docs                 refresh the <!-- j2pk:NAME --> doc sections (tick counts) after verify
    python kit/j2pk.py ui | dashboard       terminal menu / local web page over the gates
    @@ID@@\port\build_dist.bat [version]     the release package

## Layout

| Path | What |
|---|---|
| `port.json` | id, JAR identity, emitted classes, widths, the oracle's description of the game |
| `tools/fixes.py` | asserting decompiler fixes (PATCHES, WIDEN, OVERLOADS, COND_CASTS, METHOD_PATCHES) |
| `tools/scenarios.py` | the oracle's system properties and scripted key input |
| `tools/port_patches.py`, `tools/port_java/` | desktop patches and added port classes |
| `tools/oracle/` | optional OracleHooks.java (per-game oracle code) |
| `@@ID@@/docs/` | names.map, accepted narrowing findings |
| `@@ID@@/port/engine/` | engine_glue.cpp (the only C++ that sees game identifiers), game_host.h, game_input.h |
| `@@ID@@/port/launcher/` | game_identity.h, launcher.rc, art |
