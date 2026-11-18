# Debugging tools (rescued)

These tools found the hardest bugs in the four Prince of Persia ports. They were copied from a
working session and are being moved behind `j2pk` commands (plan, Phase 4). Until then, run them
directly. `ref_oracle*.py` and `trace_cmp.py` now get the oracle helpers from the kit
(`j2pk/compat.py`) instead of a game's old tools/check_engine.py; they have not been rerun since.
`gates.py` and `treehash.py` became `j2pk verify` and `j2pk/treehash.py`. Tools marked *hard-coded* still name a Forgotten Sands path, the scratchpad or a
local JDK path and need their arguments generalized first.

| Tool | What it does | State |
|---|---|---|
| `errmeth.py <javac log>` | Groups javac errors by enclosing method, with counts | superseded: `j2pk errors` |
| `errlines.py <javac log>` | One line per error: file:line, method, message, source line | superseded: `j2pk errors --lines` |
| `showm.py <File.java> <line> [log]` | Prints a method from a line, marking error lines | superseded: `j2pk method Class:LINE` |
| `castctx.sh` | i2b/i2s/i2c sites with context, original vs rebuilt method | hard-coded |
| `narrow_locals.py <file> "<sig>"` | byte/short/char locals of a method and their compound assignments | generic |
| `auto_widen.py <repo> <id>` | Suggests WIDEN entries until narrowing counts match the original | hard-coded (JDK) |
| `opdiff.py`, `opdiff2.py <repo> <id>` | Per-method opcode histograms, original vs recompiled | hard-coded (JDK) |
| `ref_oracle.py <repo> <id> <seed> <ticks> <names>` | Runs the oracle on the recompiled reference source: tells decompile bugs from translation bugs | superseded: `j2pk bisect SEED --no-trace` |
| `ref_oracle_dbg.py` | The same, keeping its work tree for instrumentation | generic |
| `trace_cmp.py` | JDI method-entry trace of one tick, original vs recompiled (`kit/oracle/TickTrace.java`) | superseded: `j2pk bisect SEED [--tick T]` |
| `instr.py` | Example: value logging in a copy of FS `Engine.I` | example only |
| `add_autonames.py <repo>` | Adds automatic same-name member renames to a repo's build_reference.py | one-off migration |
| `clone_from.py`, `clone_repo.py` | Clone a PoP repo's infrastructure with mechanical renames (replaced by `j2pk new`) | superseded later |
| `gen_docs.py <repo> <json>` | Writes README, AGENTS, NATIVE_ENGINE and ROADMAP from `<id>/docs/docs.json` | superseded: `j2pk docs` |
| `ppm2png.py <out> <ppm>...` | Side-by-side PNG of check-exe screenshots (Pillow) | generic |
| `sim.py`, `sim2.py` | File similarity across repos (the survey behind the plan) | hard-coded |
| `neutral_names.py [--check] <path>...` | Renames pop/POP_ to the kit's j2me/GAME_ names in a port's sources | generic |
