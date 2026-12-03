# J2ME port playbook

How a phone game becomes a native Windows port with this kit. Each phase has an exit check; a port's
`PORT_STATUS.md` says which phase it is in. Commands are `python kit/j2pk.py <command>` (written
`j2pk` below) from the game repo.

Working rules that keep sessions short:

- Run `j2pk verify` (or `--stages a,b`) and read its one-line results; open a log in
  `<id>/analysis/logs/` only when its gate fails, and then only the part that names the failure.
- Never read whole generated files (`<id>/decompiled`, `src`, `port/gen`). Use `j2pk outline CLASS`
  (member line ranges, `--calls NAME`), `j2pk bytecode CLASS METHOD`, and grep.
- One change, then the gate that covers it. A fix without its gate result is not done.
- Update `PORT_STATUS.md` before ending a session. `j2pk status` prints its phase, the next TODO,
  the gates' last results and whether the kit submodule is behind; `j2pk sync --check` reports
  template changes since `j2pk new`.
- `.claude/settings.json` (from the template) allows `j2pk`, read-only git, cmake, ninja, ctest and
  the build scripts without a prompt, once the workspace is trusted (open Claude Code there once).
  Its hooks run `j2pk patches --check` after every edit to `tools/port_patches.py` or `tools/fixes.py`
  (a broken entry is reported at once) and warn on shell commands using `/tmp`. The build scripts
  start a fresh CMake cache when the configure options (`J2PK_CMAKE_ARGS`) change.
- For people: `j2pk ui` (terminal menu: gates, run one with a key, read a log) and `j2pk dashboard`
  (a local page over every port next to the kit). Both run the same `verify` stages.

## 0. New repository

    python <kit>/j2pk.py new ../my-port --jar GAME.jar --id xx --title "Title" --screen 240x320 \
        --exe xx --platform NokiaN73 --owner <github user>

Reads the JAR (SHA-256, manifest, class hierarchy, resources), finds the MIDlet and the canvas, and
writes the whole repo: `port.json`, `AGENTS.md`/`CLAUDE.md`, `PORT_STATUS.md`, `tools/`, the port's
CMake, glue, host headers, launcher identity, CI and release workflows, placeholder art, and the kit
as the `kit/` submodule. The screen size is the canvas size the game draws for (`getWidth()` in the
decompiled canvas, or the handset's spec). Then `j2pk bootstrap`.

Before starting: [references/approaches.md](references/approaches.md) (translate, hand-write, or not
J2ME) and [references/engines.md](references/engines.md) (the closest existing port to copy from).

Exit: `j2pk config` shows the port.

## 1. Reference Java

`j2pk reference` extracts the JAR (SHA-256 checked), decompiles it with Vineflower, renames with
`names.map` (`kit/java/ChRenamer.java` on the class files' symbol tables), applies
`tools/fixes.py`, and compile-checks `<id>/src` against the MIDP stubs.

**Decompiler.** `port.json` `"decompiler"`: `"vineflower"` (the default; every port made before
the choice) or `"sporeflower"` (`j2pk new --decompiler sporeflower`). Sporeflower
([hourianto/sporeflower](https://github.com/hourianto/sporeflower), a native binary pinned with
its SHA-256 in `j2pk/javatools.py`, downloaded on first use) was written for J2ME bytecode: on the
three Assassin's Creed JARs its source compiled with 0 errors and no `tools/fixes.py`, and the
native oracle was identical (AC I 16,302 ticks, AC III 14,810), where Vineflower needed
`split_locals`, narrowing fixes and per-game repairs. Prefer it for a new port; keep Vineflower
for the existing ones (their fixes and patches match its text) and as the fallback when
Sporeflower fails a method. With Sporeflower:
- the class files are renamed first (`kit/java/RenameClasses.java`, the same keys and names as
  ChRenamer), so the source carries the kit's names and `names.merged.map` stays the truth for
  narrowing, bisect, translate and the oracle. Members Sporeflower would rename itself (a field
  named like its own class) get the kit's name-and-type-code names first (`clash_names`); one it
  still renames stops `reference` with the names to put in `names.map`.
- no `split_locals` pass (Sporeflower types reused slots itself); a method it cannot decompile
  (its `--json` report) fails `reference`.
- interface constants a `<clinit>` computes come as `$Init.valueN()` helpers; `reference` inlines
  them (J2Cpp does not translate nested classes).
- it may copy a shared exit block into two branches: `j2pk narrowing` then reports a call the
  original makes once more often ("rebuilt-only"). Accept it after the oracle agrees.
- it drops code it proves unreachable: Gameloft's optimizer leaves repeated tests (`if (x == 50)`
  right after a test that returned on it) and branches on constant flags, so narrowing reports
  calls only the original makes ("original-only"). Trace every such finding in the bytecode before
  accepting it: on N.O.V.A. one was a live `if (f())` it dropped, keeping only the else branch
  (`nova-remastered` `tools/fixes.py`), on a path the oracle's fuzz never took.
- it declares fields in its own order: `translate` and `bisect` fingerprint them in the class
  files' order (`field_order`), so the oracle compares like with like.
- port patches and fixes are written against its text, not Vineflower's (indentation, `vN` and
  `pN` names, hex constants).

Automatic on every run (no per-game entry; each is the same program by construction):

- `port.json` `"split_locals": true` (the template default; off for ports made before it): before
  decompiling, `kit/java/PrepareClasses.java` gives every value that shares a local slot with an
  unrelated one its own slot (reaching definitions, ASM), and casts null receivers
  (`aconst_null; invokevirtual`) to the member's owner. Optimizer slot reuse otherwise shows up as
  dozens of type errors in one method. Log: `<id>/analysis/logs/prepare-classes.txt`.
- a JAR whose classes span several packages (`blt.Main` beside default-package classes, or
  `ngame/midlet/a` beside `a`): every class moves to the default package (`flatten_packages`, on by
  default; a clashing name becomes `ngame_midlet_a`). Java source cannot reach the default package
  from a named one. `j2pk new` sets `package` to `""` for such JARs. The prepared classes are kept in
  `<id>/analysis/classes`; `j2pk narrowing` compares against them.
- `typecode_class_prefix` is set to `"L"` by `j2pk new` when a class is named like a type code.
- a method Vineflower leaves as a "Couldn't be decompiled" stub fails `reference` (the stub would
  compile and do nothing). Vineflower's heap is `vineflower_heap` ("auto": 70% of RAM); if a split
  method still fails, it is re-prepared unsplit and decompiled again.
- array literals an optimizer stopped storing (`int[] v = new byte[]{...}`) get one variable each;
- a constructor Vineflower could not resugar around a lazy init is put back together;
- a field named like a class its code uses statically (`g.a()` vs the field `g`) takes its type code,
  along the whole inheritance chain;
- `throws` is added where javac reports an unreported checked exception (and to callers, repeatedly).

Compile errors are decompiler artifacts. `j2pk errors` groups them by method (most first);
`j2pk method Class.name --bytecode` shows one method with its error lines marked beside the original
bytecode. Fix each in `tools/fixes.py` with its bytecode evidence; never edit `src` or `decompiled`. The usual ones
(each with detection and where it was first fixed: [references/decompiler-artifacts.md](references/decompiler-artifacts.md)):

| Symptom | Bytecode | Fix |
|---|---|---|
| `possible lossy conversion from int to char/byte/short` on a local | the local is stored with `istore`, no `i2c`/`i2b`/`i2s` | `WIDEN` the declaration to int |
| a narrow local that wraps (loop counter, offset, accumulator, bit buffer) | `iadd`/`ior`/`ishl` with no narrowing before `istore` | `WIDEN` (found by `j2pk narrowing`, not by javac) |
| `(short)(c ? K1 : K2)` | each constant stored directly (`sipush`) | `COND_CASTS` |
| auto-unboxing, `(Integer)x` passed as int | `checkcast Integer; invokevirtual intValue` | `PATCHES`: make `.intValue()` explicit (CLDC has no unboxing) |
| a call resolves to another overload (a short argument selects `m(short)`) | `invokevirtual m:(I)V` | `PATCHES`/`OVERLOADS`: cast the argument |
| static field read before its initializer | `<clinit>` assigns in another order than Vineflower's field initializers | `PATCHES`: move the initializer (keep javac's `<clinit>` order) |
| `call targets differ` naming the declaring class vs the receiver's | old compilers name the declaring class | accept in `narrowing_accepted.txt` with that reason |

Same-named fields (obfuscators reuse `a` for every type) and return-type-only overloads are renamed
automatically (`a_i`, `a_Ai`, `a_z`: name + type code). Rename the main classes in `names.map` once
you know them (canvas, MIDlet, sprite, sound, tables); `port.json` keeps the JAR's class names.
A same-named field is renamed by its descriptor key (`field ak.a:Lbk; screenManager`, the key as
`<id>/analysis/names.merged.map` lists it); a `names.map` line wins over the automatic one. A class
name the C++ runtime already has in `namespace j2me` (`Font`, `Image`, `Sprite`, ...) stops
`j2pk reference` (Galaxy on Fire's bitmap font is `BitmapFont`).

`j2pk narrowing` recompiles `src` and compares each method's narrowing casts and call targets with
the original class files. Every new finding is either a fix or an accepted line with a reason.
Run `j2pk narrowing --fix --write` first: per finding it tries widening each byte/short/char local
(alone, together with the locals it is assigned to, then in pairs) and casting the constants of a
`(byte)(c ? K1 : K2)`, recompiles only that class, keeps what brings every count to the original,
and writes the `WIDEN` / `METHOD_PATCHES` entries with the counts as evidence. Then `j2pk reference`
and `j2pk narrowing` again; what it lists under "by hand" is yours. A narrowing right before an
array store that truncates at least as much (`i2b; bastore`) is not counted: it is a no-op.

Exit: compile check OK; `j2pk narrowing` 0 new findings.

## 2. The oracle (before any desktop change)

`j2pk oracle` runs the ORIGINAL class files (`kit/oracle/EngineOracle.java` on a no-draw MIDP
adapter, with `System`, `Thread` and `Random` rewritten to the oracle's clock and scheduler) against
the translated engine's headless checker, with the same scripted input and seed, and compares a
fingerprint of every static field, the canvas and every game object held in statics after every
tick. Both sides follow one schedule: a tick ends at each paint, or after 100 ms of game clock.

Describe the game in `port.json`'s `oracle` block (kit/oracle/EngineOracle.java documents each key):

- `classes`: the fingerprint order (the generated `gen/game_port.h` follows it too).
- `midlet`, `canvas`: found by `j2pk new`.
- `state`: the canvas's static int state field (`j2pk outline CANVAS`; the switch in `paint`/`run`),
  or `Class.field` for another class's static int (Postal Babes: `f.a`, the canvas only paints).
- `threads`: `services` (each extra thread gets one slice per tick end; the default) or `hook`
  (extra threads only recorded; the game services them by hand in `tools/oracle/OracleHooks.java`
  and in `engine_glue.cpp`'s `Config::boundary`; use it when a thread blocks on a monitor:
  `Object.wait()` aborts in the runtime, N.O.V.A. Legacy's MIDlet thread waits for the frame's
  `notifyAll` and is serviced at tick ends). The game thread is the canvas's Runnable, the MIDlet's
  own (a MIDlet that implements Runnable, Postal Babes) or a `java.util.Timer`'s thread (Tomb
  Raider: a `TimerTask` runs the game every 100 ms), else (`hook`) the first thread started. A
  Timer's thread sleeps the delay, then runs the task and sleeps to the next period on the game
  clock, the same loop on both sides (`jrt.h` `TimerThread`, `oracle/OracleTimer.java`).
- `pointer`: `direct` or `portrait` for touch games; `stop_on_destroy` if the game exits itself.
  `rotated` for a portrait phone whose game draws its landscape picture turned a quarter turn into
  the portrait screen (each draw at `(480 - y, x)`; AC III): `oracle.width/height` stay portrait,
  the glue gives the game a portrait screen with `sched::Config::rotated` (the host sees landscape)
  and sends touches as `(portrait width - y, x)`; scripts touch in landscape pixels. A rotated
  picture looks clipped and sideways in checker screenshots (`--shot`) until this is set.
  A touch game also sets `GAME_POINTER 1` in `game_host.h`: the checker then plays the scripts'
  `P`/`D`/`R` events (`kit/j2pk/script.py` `touch`) through the glue's `pointerPressed`/`Dragged`/`Released`.
  If the game draws its own on-screen buttons, wrap their drawing and hit tests in
  `if (PortNative.gameTouchControls())` and set `GAME_OWN_TOUCH_CONTROLS 1` (players can then hide
  them; [references/android.md](references/android.md), games that draw their own touch controls).
- `ignore`: `Class.field` entries (original names; statics and the canvas's fields) hashed by array
  length only, for state the no-draw oracle cannot have: a buffer filled by `Image.getRGB` from an
  offscreen image the game draws into (Assassin's Creed doubles its 240x320 picture by hand).
  `Class.field:DESC` (`e.au:[I`) names one of several same-named fields (Zombie Infection: `au` is
  an int, the int[] getRGB buffer and a boolean).
- `walk_canvas_objects` (true): also the fields of the game objects the canvas's fields hold (and
  1-D arrays of them). Without it a game whose state lives in its MIDlet or another object reached
  from the canvas (Tomb Raider: the MIDlet holds everything, the statics are a Random) compares
  almost nothing; with it Tomb Raider's first run found a charset difference at tick 377.

`tools/scenarios.py`: `SYS_PROPS` (platform, manifest values, screen) and `scenario(seed, ticks)`,
a boot sequence to gameplay plus seeded key mashing (`kit/j2pk/script.py`). Optional
`DEFAULT_TICKS` (the oracle's length) and `REPLAY_TICKS` (the replay gate's, default 2500): both must
reach well into gameplay (N.O.V.A. loads behind its logo for about 2050 ticks of 1 ms frames).

Triage of a divergence (the oracle prints the first differing tick and fields; the full procedure,
with scheduler failures and where each fix goes: [references/oracle-triage.md](references/oracle-triage.md)):

1. A field differs from tick 0-1: static initializer order or values (`portClinitAll` order,
   a `PATCHES` initializer fix), or a system/app property (`SYS_PROPS`, `game_host.h`).
2. Narrow-value differences (a byte that should be 200, a short that wrapped): an unfixed narrowing
   artifact; run `j2pk narrowing`.
3. Differences right after input: key codes or `getGameAction` (adapter `Canvas` vs `midp.cpp`).
4. Random-looking differences: `java.util.Random` seeding (both seed from the game clock) or a
   string `hashCode`.
5. Text layout: font metrics (the oracle reads the checker's `--font-metrics`).
6. To tell a decompiler artifact from a translation bug: `j2pk bisect SEED`. It runs the recompiled
   reference source beside the class files; if that diverges too, it is the decompile, and it prints
   the first differing method call of that tick (original names). "Identical call sequences" means
   the difference is inside a method: `j2pk method Class.name --bytecode`. If only the native engine
   diverges (a translation or runtime bug), it compares the reference source's method entries (JDI)
   with the native engine's (J2Cpp's `J2ME_CALL` hooks, checker `--calls TICK FILE`) for that tick
   and prints the first different call (source names).

Setup the oracle needs from the game, all in one place each:
- `getAppProperty`: `game_host.h` `appProperty` and `tools/scenarios.py` `MANIFEST` (the same table;
  `j2pk new` fills both from the JAR, `--jad FILE` / `--prop K=V` add what the JAD gave). A key a
  game reads and dereferences without a null check (Glu's `Glu-Wap-Type`) must be there.
- `show_notify` (template default true): `showNotify` after `startApp` on both sides, as a phone
  does when `setCurrent` shows the canvas; games that start their thread there need it.
- `state`: the glue's `gameState()` comes from it (`portState()` in gen/game_port.h).
- `lazy_init` (top level, original class names): classes whose static initializer fails when run
  at start because it reads state the game sets up later (Galaxy on Fire: `au` builds an effect
  from `bv`'s registry). Neither side initializes them up front or fingerprints their statics;
  J2Cpp initializes them on entering a constructor or static method, where the JVM would (a class
  whose static fields other classes read directly is not a candidate). Find them all at once with
  `Class.forName(name, true, null)` over `oracle.classes` on the oracle class path.
- `late_init` (top level, original class names): classes whose static initializer reads what the
  MIDlet's `startApp` sets up (the MIDlet instance, strings the canvas constructor loads). The oracle
  initializes `oracle.classes` after `startApp` (and `showNotify`); natively `portClinitAll` runs
  before it, so these run in `portClinitLate()` right after, and J2Cpp also initializes them on
  entering a constructor or static method. Unlike `lazy_init` they stay in the fingerprint.
  Drakengard: `f`; Orcs & Elves: every class whose initializer reaches `c`; Orcs & Elves II: all
  but `App`. The sign: an NPE from `clinit` under `portClinitAll` in the checker's first run.
- `frame_ms` (oracle block): a tick that ends with a paint lasts at least this many ms of game
  clock, on both sides. For a loop that only sleeps a token 1-2 ms and times everything with
  `currentTimeMillis` (Galaxy on Fire: 33); without it a 3 s logo takes 1500 ticks and the host
  draws at 500 fps.
- `audio` (oracle block): `"mixed"` when the handset played sampled effects over its music (Sony
  Ericsson MMAPI): WAV gets a channel of its own, so an effect no longer stops the music, on both
  sides (`sched::Config::audioMixed`, `midp.h` `g_audioMixed`, the oracle's `Sound` channels). The
  sign: a game that keeps MIDI and WAV Players apart and never restarts the music after an effect
  (Devil May Cry 3D, `c`). Default: one channel, as on Nokia handsets. The Android host still has
  one player for both.

The same on both sides by construction (no per-game entry):
- `Display.getCurrent()` returns what `setCurrent` set (it was null before 2026-11-26; Orcs &
  Elves II flushes only while its canvas is current).
- the high-level screens `Form` (with `TextField`, `StringItem`), `Alert`: while one is current the
  canvas is hidden (`isShown` false, `repaint`/`serviceRepaints` do nothing) and keys go to it
  (`midp.h` `Screen::key`: printable codes type, -8 deletes, -5/-6/Enter the first command, -7 the
  second, through the generated `portCommandAction`). The kit draws it; the Windows host types
  into it (`gameapi::textEntryActive`). Drakengard asks for a high-score name this way.
- a `flushGraphics`/`serviceRepaints` from outside the game thread (`startApp`, a service thread)
  paints without ending the tick (Orcs & Elves flushes in its canvas constructor).
- `Runtime.freeMemory/totalMemory` are the native constants in the oracle too (`OracleRuntime`);
  `microedition.locale` is "en" in the checker and the oracle, as on every host.
- a boxed value or String held in an Object field is fingerprinted by value on both sides.
- class initialization as in the JVM: each `clinit()` runs once, after its superclass, and a static
  initializer statement that touches another game class (static field or call, `new`) initializes
  it there first. A cycle (Asphalt 6: `g` reads `h.K`, `h` reads `g.au`) then runs as on the phone;
  `portClinitAll` keeps `clinit_order` as the entry order.
- a busy wait for another thread (an empty loop whose test only reads: `while (ar[0] != null) {}`,
  waiting for paint) yields each iteration: J2Cpp emits `Thread::yield()` in it and the oracle
  gives the class files the same (`kit/java/SpinYield.java`, listed in
  `<id>/analysis/logs/oracle-spin-waits.txt`). A run that ends behaves as before; one that would
  spin forever lets the paint run.
- every paint starts untranslated with the whole screen as the clip (a clip left by the last paint
  made Gangstar Rio cull sprites only in the oracle).
- `new String(byte[])` and `getBytes()` without an encoding are ISO-8859-1 (the oracle JVM runs
  with `-Dfile.encoding=ISO-8859-1`, as the runtime decodes).
- the JAR's `/META-INF/MANIFEST.MF` is a resource (a game may read its own properties there).
- J2Cpp translates `finally` (a scope guard, `jfinally`; not with return/break/continue inside it)
  and `this(...)` constructor chaining (a delegating constructor that skips the field initializers).
- a constructor that calls a method of `this` a subclass overrides (directly or through other
  methods of `this`) reaches the override with the subclass's fields kept, as in Java: J2Cpp builds
  that class family in two phases (`ctor_N` / `new_N`, `findTwoPhase`; Galaxy on Fire's `ah` calls
  `e()`, which `bp` overrides to make its Camera). A family that extends a library class cannot,
  and J2Cpp warns.
- a game interface whose implementers all have one superclass sits between them in C++ (`struct
  cq : aq`, `struct bb : cq`), so casts, `instanceof` and calls through it work (`hostInterfaces`).
  An interface whose implementers have different superclasses works only for those extending
  Object; an interface extending another is not supported.

Exit: `j2pk oracle` identical on all scenarios, gameplay states visited.

## 3. The glue

`<id>/port/engine/engine_glue.cpp` is the only C++ that sees game identifiers. The kit does the
schedule, clock, screen and in-between frames (`kit/host/engine_sched.h`); the glue says which
canvas, how threads run (`portRun`, generated), the start sequence (MIDlet `startApp`), the state
and `inGameplay()`. `game_host.h` is the identity, frame rate and widths; `game_input.h` the controls.

Exit: `<id>\port\build.bat Release`; the game plays; `j2pk oracle` still identical.

## 4. Desktop changes

Desktop features are `tools/port_patches.py` (asserting text patches on a copy of `src`) and
`tools/port_java/` (added classes, e.g. `PortConfig` with the view width, `PortMenu`). Rules:

- No field is added to the game's classes; port state lives in port classes.
- At the original width with the original menus every helper returns the original value, so the
  oracle still compares the shipped engine (`j2pk oracle` must stay identical).
- Widescreen ([references/widescreen-patterns.md](references/widescreen-patterns.md): fixed phone
  layout vs layout computed from the screen size, and the usual hard-coded sites): never replace the original width globally. Centre the original layout for the frame
  (translate the Graphics), widen only the world view: the camera centre and clamps, the visible
  rectangle actors are culled against, the tile buffer and its blits. Menus and HUD stay at the
  original width, centred; fill the sides (`PortNative.sides`).
- Smooth motion: `PortNative.layerWorld/layerTiles/layerActor/layerScreen` label draw calls so the
  host can interpolate between ticks; they never change state. Register every scrolling ring buffer
  with `PortNative.tileBuffer(image, w, h)` (any number: Blood+'s parallax layers each have one) so
  shifted blits wrap; label actors with `layerActor(actor, screenX, screenY)` and return to
  `layerWorld` after each. Gate the labels on the host's interpolation setting. A label keeps the
  clip current when it is set as its layer's clip, and in-between frames draw that layer inside
  it: set the full clip before `layerWorld` if the previous drawing left a small one (AC II's
  backdrop blits; otherwise the tiles and actors vanish from the in-between frames while the
  replay gate still passes). Check by eye: checker `--mid-shot T FILE` in one run, `--shot T FILE`
  in another (in the same run the shot shows the in-between frame too). `j2pk verify`'s replay gate checks
  that interpolation reproduces every tick exactly.
- In-game PC options: a port menu entry and state calling `PortNative.setting*` (an entry the game
  hides anyway can become it, as Blood+'s menu item 9; `options.optionsMenu`, never in the oracle).
  The port's own classes are initialized by `portClinitAll()` after the game's. See a finished
  port's `PortMenu.java` for the pattern (TT, Blood+); it must use the game's own fonts. List the
  pages with `PortNative.pageCount()` / `pageName(page)`, not a fixed array: 0-3 are display,
  audio, keyboard and gamepad as before, 4 is CONTROLS (input smoothing), and Android adds 5, TOUCH.
  Check it in screenshots with the checker's `--options-menu --sample-settings --shot T FILE`
  (stand-in pages and rows). A touch game's screen also takes taps (rows, Back) and swallows the
  release of a touch it took, or the release lands on the menu underneath once it closes (the AC
  ports: menu tables of item ids get one more id, as in `PortMenu.install`).
- Controls. The host smooths input for every game (CONTROLS page, `[controls]` in settings.ini;
  `kit/host/host_core.h`): NEWEST DIRECTION (of two opposite directions the newest wins, the older
  comes back when it ends), STICK SMOOTHING (hysteresis at the deadzone, a wider Left/Right sector)
  and TAP HOLD (a press lasts at least N ticks, so short taps and touch buttons are not lost).
  These change only what the host sends, never the engine. Map context-dependent keys in
  `game_input.h`'s `gameKeyFor(action, ctx)`, with `inputContext()` returning more than 0/1 where a
  screen reads other keys (WW's death prompt is 2: Jump and Attack answer TRY AGAIN).
- Input buffer (game-side, optional). The game acts on a jump or attack only in the tick it is new
  and only in some states, so a press made while landing or turning is lost. In
  `tools/port_java/PortConfig.java`: `static boolean inputBuffer` and `static void inputTick()`,
  patched in right where the game latches its keys (WW: after `bt = ~bs & bu; bs = bu;`; SoT: at
  the start of `Game.e()`, before presses become holds). While the key is still held, a press no
  state that reads it has seen is offered again once, when the player can act on it, at most a
  few ticks (3-5) after the press; a press the game could act on is never repeated, and nothing
  happens outside free play or in a fight. Then `#define GAME_INPUT_BUFFER 1` in `game_host.h`:
  the host shows INPUT BUFFER and the glue passes `Options.inputBuffer`. Off in the checker and
  the oracle; check it with scripted runs (the checker's `--input-buffer`, `--describe`) and `--verify-replay` with it on.

Exit: `j2pk verify` all gates.

## 5. Android

`<id>/android` is a Gradle project around the same `port/gen` (`kit/cmake/j2me_android.cmake`,
`kit/host/android/host_android.cpp`, `kit/android/java`). `j2pk android [--release] [--install]`
builds it with the Android SDK, NDK r27 and CMake 3.22 (Android Studio's SDK Manager). The APK has
no game data: on first start the player picks their JAR (checked like the launcher does);
`--with-jar` bundles `roms/<jar>` for your own devices only.

Everything on the PC options pages works on Android (DISPLAY has ORIENTATION instead of
FULLSCREEN), plus TOUCH: the on-screen controls (auto/on/off, opacity, size, fixed or floating
d-pad, vibration, EDIT LAYOUT to drag and pinch them, per orientation). Gamepads use the same
bindings and remapping as XInput (Xbox button positions). Choose the touch buttons in
`game_input.h` (`GAME_TOUCH_BUTTONS`); [references/android.md](references/android.md) has the
details, what the generated code needs from Clang, and dual-screen handhelds.

Exit: the APK starts, imports the JAR, plays with touch and a gamepad in both orientations.

### Linux, macOS, PS Vita

The same `port/CMakeLists.txt` builds the SDL2 host (`kit/host/sdl`, `kit/cmake/j2me_sdl.cmake`)
with any non-Windows toolchain: `j2pk desktop [--package]` on Linux or macOS (on Windows it runs
in WSL and makes a Linux build), `j2pk vita [--with-jar]` with VitaSDK. Music plays on the kit's
software synthesizer, fonts come from FreeType, settings and options pages are the shared ones.
[references/linux-macos-vita.md](references/linux-macos-vita.md) has the dependencies, where
files go, the Vita's title id, LiveArea images and font, and what is verified.

Exit: `j2pk desktop` builds and its tests pass; the game starts with the JAR and plays with a
keyboard and a gamepad. Vita: the VPK installs, finds the JAR in `ux0:data/<folder>/` and plays.

## 6. Release

Real launcher art (`launcher/assets`, nothing from the game), README, `build_dist.bat`, CI green,
`git tag vX.Y.Z` (the release workflow builds, packages and publishes; installed launchers update).

Docs state numbers only from gates: put each claim (oracle ticks, scenarios, replay widths) in a
`<!-- j2pk:NAME -->` ... `<!-- /j2pk:NAME -->` section whose text is `<id>/docs/docs.json`'s entry `NAME`
with placeholders (`@@ORACLE_TICKS@@`, `@@REPLAY_WIDTHS@@`; `j2pk docs --help` lists them), then run
`j2pk docs` after `j2pk verify`. `j2pk docs --check` fails when a section is out of date; a section
whose gate has no passing result is kept and reported, never filled with a guess.

## Reference ports

`pop-tt-remastered` (Two Thrones: keys, hook thread model, widescreen and PC options),
`pop-fs-remastered` (Forgotten Sands: touch, service threads), `pop-ww-remastered`,
`pop-sot-remastered`, `soul-of-darkness-remastered`. Look there for a worked example of a pattern,
by grep, not by reading whole files.
