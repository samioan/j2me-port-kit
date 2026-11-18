# Merge notes

Where each kit file came from, and what the other copies had that the kit version does not.
"Only there" counts lines (ignoring line endings) present in a copy and missing from the kit file.

## runtime/ (from pop-fs-remastered, 2026-11-18)

| File | SoT | WW | TT | Soul of Darkness |
|---|---|---|---|---|
| jrt.h | 9 only there (see below) | superset | superset | other lineage, `namespace sod`; 13 only there |
| jrt.cpp | 1 only there (`Thread::sleep` real sleep) | identical (CRLF) | identical | 4 only there |
| midp.h | 3 only there (no-op `repaint`/`serviceRepaints`) | superset | superset | 51 only there |
| midp.cpp | identical | identical | identical | 125 only there |
| inflate.*, host_midi.* | identical | identical | identical | namespace / older |

SoT differences to settle at its migration (plan 5), each checked by the SoT oracle:
- `System::arraycopy`: SoT has the older same-type-only copy; the kit adds ArrayStoreException
  and element-checked reference copies. Same result for same-type arrays.
- `Thread`: SoT has a standalone `Thread { sleep (real sleep), yield {} }`; the kit's Thread is
  hook-based (the glue's fiber clock). SoT's glue must install the hooks or keep its old timing.
- `Canvas::repaint/serviceRepaints`: no-ops in SoT; the kit routes them to glue hooks, which are
  null (no-op) unless the glue sets them.

Soul of Darkness is the older lineage of the same runtime, in `namespace sod`. It moves after the
namespace rename (plan 2.3) and gets its own merge pass.

## host/

- host_zip.cpp: from FS; identical in SoT/WW/TT. Depends on host_util.h (moves in plan 3.4).
