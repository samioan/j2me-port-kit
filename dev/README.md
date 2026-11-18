# Debugging tools (rescued)

These tools found the hardest bugs in the four Prince of Persia ports. They were copied unchanged
from a working session and are being moved behind `j2pk` commands (plan, Phase 4). Until then, run
them directly. Tools marked *hard-coded* still name a Forgotten Sands path, the scratchpad or a
local JDK path and need their arguments generalized first.

| Tool | What it does | State |
|---|---|---|
| `errmeth.py <javac log>` | Groups javac errors by enclosing method, with counts | generic |
| `errlines.py <javac log>` | One line per error: file:line, method, message, source line | generic |
| `showm.py <File.java> <line> [log]` | Prints a method from a line, marking error lines | hard-coded |
| `castctx.sh` | i2b/i2s/i2c sites with context, original vs rebuilt method | hard-coded |
| `narrow_locals.py <file> "<sig>"` | byte/short/char locals of a method and their compound assignments | generic |
| `auto_widen.py <repo> <id>` | Suggests WIDEN entries until narrowing counts match the original | hard-coded (JDK) |
| `opdiff.py`, `opdiff2.py <repo> <id>` | Per-method opcode histograms, original vs recompiled | hard-coded (JDK) |
| `ref_oracle.py <repo> <id> <seed> <ticks> <names>` | Runs the oracle on the recompiled reference source: tells decompile bugs from translation bugs | generic |
| `ref_oracle_dbg.py` | The same, keeping its work tree for instrumentation | generic |
| `trace_cmp.py` + `TickTrace.java` | JDI method-entry trace of one tick, original vs recompiled | generic |
| `instr.py` | Example: value logging in a copy of FS `Engine.I` | example only |
| `add_autonames.py <repo>` | Adds automatic same-name member renames to a repo's build_reference.py | one-off migration |
| `clone_from.py`, `clone_repo.py` | Clone a PoP repo's infrastructure with mechanical renames (replaced by `j2pk new`) | superseded later |
| `gen_docs.py <repo> <json>` | Writes README, AGENTS, NATIVE_ENGINE and ROADMAP from `<id>/docs/docs.json` | generic |
| `ppm2png.py <out> <ppm>...` | Side-by-side PNG of check-exe screenshots (Pillow) | generic |
| `sim.py`, `sim2.py` | File similarity across repos (the survey behind the plan) | hard-coded |
