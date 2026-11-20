---
name: j2me-new-port
description: Start a native Windows port of a J2ME (phone) game from its JAR with the j2me-port-kit, or continue one. Use when the user wants to decompile/port/remaster a J2ME .jar game, or asks how a port should be done "like the other projects".
---

The kit is `C:\Users\Admin\Desktop\Projects\j2me-port-kit` (its playbook: `docs/PLAYBOOK.md`).
Every port is a repo with the kit as the `kit/` submodule; do not copy files from older ports.

New port:

0. If it is unclear whether the game should be translated at all, or which existing port it
   resembles: `docs/references/approaches.md` and `docs/references/engines.md` in the kit.
1. Find the canvas size the game draws for (the handset's screen; confirm later from the decompiled
   canvas's `getWidth()`/`getHeight()` use). Ask the user for title and id if unclear.
2. Create the repo next to the kit:

       python C:\Users\Admin\Desktop\Projects\j2me-port-kit\j2pk.py new ..\<repo> --jar <JAR> --id <id> --title "<Title>" --screen WxH --exe <id> --platform <microedition.platform> --owner samioan --decompiler sporeflower

   Sporeflower is the preferred decompiler for new ports (PLAYBOOK section 1); drop the option
   (Vineflower) only if Sporeflower cannot decompile a method.

3. In the new repo: `python kit/j2pk.py bootstrap`, then `python kit/j2pk.py reference`, then follow
   `PORT_STATUS.md` and the playbook phase by phase (the repo's own `j2me-port` skill applies there).

Existing port (has `port.json`): read its `PORT_STATUS.md` first, then the playbook section for its
phase. Ports made before the kit (`pop-*-remastered` other than pop-tt, gow, rac, tes, shadowkey,
soul-of-darkness) keep their own tools; use them as worked examples by grep only.

Never commit JARs or extracted data, never push or create GitHub repos without asking.
