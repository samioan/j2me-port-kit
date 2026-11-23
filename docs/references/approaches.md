# Which approach for which game

Three ways the existing ports were made. The default for a new J2ME game is the first.

## 1. Translate with J2Cpp and check with the oracle (the kit's pipeline)

Decompile, rename, fix until the reference source recompiles to the original's behaviour, translate
it mechanically to C++, and prove the result with `j2pk oracle` tick by tick against the original
class files.

**Use it when:** the game is a J2ME JAR whose logic is in its own classes (almost always), and you
want the original's behaviour exactly, including its bugs. It is the only approach with a
machine-checked equivalence claim.

**Cost:** fixing decompiler artifacts until the reference compiles (`decompiler-artifacts.md`), and
an oracle description of the game (`port.json` oracle block, `tools/scenarios.py`). On the Warrior
Within JAR, `j2pk new` to an oracle run took the template untouched except one `WIDEN`.

**Used by:** the four Prince of Persia ports, Soul of Darkness.

## 2. A hand-written engine

Read the decompiled source as a specification and write a native engine by hand.

**Use it when:** translation cannot work or is not worth it: the game is mostly data driven and the
code is a thin interpreter over it, the JAR's code is so damaged by its optimizer that a compiling
reference is out of reach, or several builds of one game differ enough that one clean engine is
simpler than several translations. Expect no equivalence proof; keep a list of behaviours checked
by hand.

**Used by:** TES Travels (Oblivion, Stormhold, Dawnstar), Ratchet & Clank: Going Mobile (two builds).

## 3. The older `java2cpp.py` translation

A regex-level translator with a hand-written runtime, before J2Cpp. It has no oracle.

**Use it for:** nothing new. God of War: Betrayal and Ratchet & Clank: Clone Home still use it;
plan step 5b.4 asks whether to move them to J2Cpp (their decompiled Java is in the repos, so a test
translation is cheap). Ask before doing it.

## Not J2ME at all

- An N-Gage game (Shadowkey) or another native binary: reverse engineer it with Ghidra; only the
  kit's release layer (launcher, CI, release workflow, package check) applies.
- An Android game (Dungeon Hunter 2): JADX for the Java/Kotlin side, Ghidra for native libraries;
  release layer only.

## 3D APIs

`j2pk new` gives a JAR that uses M3G (JSR-184) or Mascot Capsule v3 that package's compile stubs
(`port.json` "stubs": `jsr184.jar`, `mascot3.jar`, built from `kit/java/stubs`).

- Mascot Capsule v3 (`com.mascotcapsule.micro3d.v3`) is supported: `kit/runtime/micro3d.h` and
  `micro3d.cpp` (the math and everything a game reads back, the same arithmetic as the oracle's
  `oracle/adapter/com/mascotcapsule/micro3d/v3`), `micro3d_render.cpp` (.mbac and .mtra version 5,
  BMP textures, a software renderer; drawing exists only natively). Devil May Cry 3D.
  `J2PK_DUMP3D=DIR` (checker) and `-Doracle.dump3d=DIR` (`J2PK_JVM_OPTS`) save every model,
  animation and texture a game loads, to compare the two sides or study a format.
  HD 3D (`kit/runtime/hd3d.h`): while the Windows host draws with Direct3D 11
  (`host/win32_d3d11.cpp`), every flush into the screen is also kept as triangles, with the screen
  before the first flush and the 2D each later stretch of the paint changed; the host composes them
  in paint order at the window's resolution (or 2-4x the screen), with MSAA. The software renderer
  still draws the screen image, so the checker, the oracle and smooth motion see no difference.
  DISPLAY page: 3D RESOLUTION (NATIVE, ORIGINAL, 2X-4X) and ANTI-ALIASING, once the game drew 3D.
  `--shot TICK FILE` on the game writes the presented picture and the screen image (`.screen.ppm`).
  `tests/hd3d_test.cpp` checks the capture. Not yet: M3G flushes, the SDL and Android hosts, and
  2D that smooth motion moves between ticks while an HD frame is shown (the tick's frame is shown).
- M3G (`javax.microedition.m3g`) is supported the same way: `kit/runtime/m3g.h` and `m3g.cpp`
  (the object model, argument checks and the `.m3g` loader, member for member the oracle's
  `oracle/adapter/javax/microedition/m3g`, so what a game reads back agrees) and `m3g_render.cpp`
  (native only: scene graph traversal, layers, Material lighting, two texture units, fog, near
  clipping, culling, depth buffer, CompositingMode blending). `animate()` applies nothing and
  returns 0 on both sides; keyframe data is skipped. Galaxy on Fire. `J2PK_M3G_STATS=1` (checker)
  prints per frame the render calls, draws, triangles clipped and culled, and fragments rejected by
  the depth and alpha tests, and why a render call drew nothing (no camera, no meshes in scope).
- `lcdui.game` (`Layer`, `Sprite`, `TiledLayer`) is in the runtime and the oracle adapter
  (bounding-box collisions only).

## Deciding

1. Is it a JAR with its logic in its own classes? If not, approach "not J2ME" or 2.
2. Run `j2pk new`, then `j2pk reference`. If the compile errors are a few dozen of the kinds in
   `decompiler-artifacts.md`, continue with approach 1.
3. If the errors are mostly one kind of optimizer damage across most methods (FS had this and still
   went with 1 using method-scoped slot splits), estimate the repair against writing the engine; ask
   the user before switching to 2.
