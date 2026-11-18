# Widescreen patterns

Two kinds of J2ME game, and they need opposite approaches. Find out which one you have before
writing a patch: `grep -n "<base width>\|<half width>" <id>/src/*.java | wc -l` and look at where
the screen size comes from.

## A. Fixed phone layout (most games)

The code hard-codes the handset's width (and half of it) in the camera, the tile buffer, menus and
the HUD. Sands of Time (176), Warrior Within and The Two Thrones (352) are this kind.

**Pattern:** draw every frame with the original layout centred (translate the Graphics by
`(view - base) / 2` in one patch at the top of `paint`, `PortConfig.beginFrame`), clear the side
strips, and widen only the world view. Menus, the HUD and interface screens keep their look.

The places that hard-code the width, in the order they usually turn up:

| Where | What it looks like | Widened to |
|---|---|---|
| camera centre | `x - 176` (half width) | `x - PortConfig.view() / 2` |
| camera clamp | `levelWidth - 352` | `levelWidth - PortConfig.view()` |
| camera look-ahead target | a shift by a fixed amount | shifted so the player stays centred |
| actor visibility / activation box | `(short)(W + 352)`, a region test | the view width (enemies then wake at the real screen edge) |
| tile ring buffer | `T = 392;` (columns x tile size) and its column count `+ 13` | sized for the widest view (`PortConfig.bufferWidth()`, `cols()`) |
| the buffer's wrapped blits | four `drawRegion`/blit calls with 352 | the view width, inside their own clips |
| sprite culling and clip | `setClip(0, 0, 352, ...)` | the view width |
| things entering at the screen edge | spawn and fly-out tests at `0` / `352` | the view edges |
| cinematic letterbox bands | `fillRect(0, y, 352, h)` | the screen width |
| a level narrower than the view | the clamp goes negative | show it whole, centred |

Rules: never replace the base width globally (one `sed` breaks menus, fonts and save data); each
site is one `tools/port_patches.py` entry with its match count; every helper returns the original
value at the base width, so `j2pk oracle` still compares the shipped engine. Verify both the base
and a wide width (`j2pk verify` replays both).

Worked examples: The Two Thrones' `tools/port_patches.py` (camera, view box, tile ring buffer and
blits, culling, spawns, bands), Warrior Within (look-ahead target, a 5/4 world scale in the
visibility box), Sands of Time (region activation, a 486-pixel buffer).

## B. Layout computed from the screen size

The code reads the canvas size once (`getWidth()`/`getHeight()` into two statics) and lays out
every screen, the HUD, touch controls and the camera from them. The Forgotten Sands (Samsung
S8000, 800x480 landscape) is this kind.

**Pattern:** set the width static to the chosen width before any class reads it (a patch in the
static initializer or the canvas constructor), then fix only the few places that still hard-code
the base width: in FS the frame buffer size, the layer cache, a gradient line buffer and the
camera's stop at a level's right end. The layout is fixed at start, so a width change applies at
the next start. Art drawn for the base width (menu backdrops) stays that size; the game fills the
rest with its own background colour.

Check that it is really kind B: `grep -n "getWidth()" <id>/src/*.java` finds the one read, and the
base width appears only a handful of times.

## Both kinds

- Base width with smooth motion off is the original presentation and the oracle's configuration.
- `PortNative.layerWorld/layerTiles/layerActor/layerScreen` label draw calls for the in-between
  frames; label the world layer at the same sites you widen. The replay gate checks that replaying
  at alpha 1 reproduces each tick exactly, at both widths.
- Width choices come from `j2pk new` (the original plus 4:3, 16:10, 16:9 and 21:9 at the original
  height); `port.json` `wide_width` is the one the gates test.
