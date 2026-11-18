---
name: j2me-port
description: Work on this repository's J2ME-to-Windows game port (decompile fixes, names, the equivalence oracle, the C++ glue, widescreen/desktop patches, releases). Use for any task in this repository that touches tools/, @@ID@@/, port.json or the kit.
---

1. Run `python kit/j2pk.py status` and read `PORT_STATUS.md` (where the port stands, open TODOs).
   Do not re-derive what it records.
2. Read only the section of `kit/docs/PLAYBOOK.md` for the current phase:
   reference (1), oracle (2), glue (3), desktop (4), release (5). Its references, read when the
   phase needs them: `kit/docs/references/decompiler-artifacts.md` (compile errors, narrowing),
   `oracle-triage.md` (a divergence), `widescreen-patterns.md` (desktop), `engines.md`, `approaches.md`.
3. Work with the `j2pk` commands, not by reading generated sources:
   - `python kit/j2pk.py verify --stages <a,b>`: one line per gate; open a log only on failure.
   - `python kit/j2pk.py outline CLASS [--calls NAME]`, `python kit/j2pk.py bytecode CLASS METHOD`, grep.
   - Compile errors: `errors`, then `method Class.name --bytecode`. Oracle divergence: `bisect SEED`.
4. Every fix goes where its kind belongs (decompiler artifact: `tools/fixes.py` with bytecode
   evidence; rename: `@@ID@@/docs/names.map`; desktop: `tools/port_patches.py`/`tools/port_java`;
   oracle: `port.json` oracle block, `tools/scenarios.py`, `tools/oracle/OracleHooks.java`).
5. Game strings never go in `kit/`; a kit bug is fixed in the kit repo, then the submodule bumped.
6. Before finishing: `python kit/j2pk.py verify`, then update `PORT_STATUS.md` (phase, last verify
   line, open items).
