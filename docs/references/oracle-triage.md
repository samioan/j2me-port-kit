# Oracle triage: when the two runs diverge

`j2pk oracle` prints the seed, the first differing tick and the fields that differ (and cells of
arrays). Work through these steps in order; each ends in a place where the fix goes.

## 1. Classify: decompile or translation

    j2pk bisect SEED

It runs the original class files and the recompiled reference source (`<id>/src`) under the same
oracle and compares both with the native trace of the last `j2pk oracle` run.

| Verdict | Meaning | Fix goes in |
|---|---|---|
| reference diverges from the original | a decompiler artifact (`decompiler-artifacts.md`) | `tools/fixes.py` (or a method-scoped repair file) |
| reference = original, native differs | translation, runtime or glue | `kit/java/J2Cpp.java`, `kit/runtime`, `<id>/port/engine/engine_glue.cpp`, or a desktop patch that is not neutral at the base width (`tools/port_patches.py`) |
| no divergence | the last oracle run was another build | rebuild Release, rerun `j2pk oracle` |

For a decompile bug, bisect prints the first method call where the two runs part ways (original
names). "Identical call sequences" means the difference is inside a method: `j2pk method C.m
--bytecode` and compare by eye with the source.

## 2. Read the shape of the difference

| What differs | Usual cause | Where |
|---|---|---|
| a static from tick 0-1 | `<clinit>` order (artifact 2), a system or app property | `fixes.py`; `tools/scenarios.py` `SYS_PROPS`; `game_host.h` |
| a byte/short value that wrapped (200 vs -56) | an unfixed narrowing artifact | `j2pk narrowing`, then `WIDEN`/`PATCHES` |
| right after a key event | key codes or `getGameAction` mapping | oracle adapter `Canvas` vs `kit/runtime/midp.cpp` |
| random-looking values | `java.util.Random` seeding (both seed from the game clock), a string `hashCode` | runtime `jrt`; the oracle's `OracleRandom` |
| text positions, line breaks | font metrics | the oracle reads the checker's `--font-metrics`; `engine_glue.cpp` font sizes |
| one counter off by one step | post-increment read (artifact 1) | `fixes.py` |
| only at a wide width or with PC menus | expected: the oracle checks the base width; at the base width a patch must be neutral | `tools/port_patches.py` (a helper that does not return the original value) |

## 3. Instrument

When the cause is still not clear: dump both sides at the tick (the oracle already wrote
`<id>/analysis/engine-oracle-dump.txt` and `engine-native-dump.txt` for the first divergence), then
`j2pk bisect SEED --tick T` for the call trace of that tick, then add a temporary trace print in a
copy of the method through a desktop patch (never in `src`), and remove it after.

## 4. Scheduler failures (not a field difference)

| Symptom | Cause | Fix |
|---|---|---|
| the oracle or the checker hangs | deadlock: a thread waits on a monitor the scheduler never releases | `port.json` oracle `threads: "hook"` and service that thread by hand (`tools/oracle/OracleHooks.java`, the glue's `Config::boundary`) |
| identical for a while, then everything differs | the wrong thread is treated as the game thread, or a second runnable runs at another point of the tick | the glue's `config.run` list; OracleHooks |
| trace lengths differ, fields identical | the game quit (MIDlet destroyed, state "exit") on one side | `port.json` `stop_on_destroy`; or the scenario reached an exit menu; shorten or change `tools/scenarios.py` |
| diverges only in long runs | a timer read with the wall clock | the engine must use the game clock only (no real sleeps, no `GetTickCount` in the engine) |

## 5. After the fix

`j2pk oracle --smoke` (seed 1, 500 ticks) for the inner loop, then `j2pk oracle` (all seeds, in
parallel), then `j2pk verify`. A fix is done only with its gate result.

## Mismatches the oracle caught in the ports, by step

As recorded in each repo (fix comments, NATIVE_ENGINE.md, the kit plan's log):

- Soul of Darkness: the save writer's overload clobbered the next byte at save offset 805 (step 2,
  call target; `OVERLOADS`); the script tick's `dup_x2` (step 2, off by one step; `PATCHES`).
- Forgotten Sands: an image created from width and height before `<clinit>` set them (step 2,
  tick 0); the cutscene clock's `dup_x2`, keyframes one frame late (step 2, off by one).
- The Two Thrones: the sound-queue runnable; without `tools/oracle/OracleHooks.java` draining it at
  each tick end the runs part at tick 151 (step 4, a second runnable).
- Warrior Within (the template dry run): 275 identical ticks, then the game's own unfixed narrowing
  findings (step 2, `j2pk narrowing` first).
- Blood+ (the first Glu game; every fix went into the kit, none into the game):
  - no game thread at all: it starts in `showNotify` (`show_notify`);
  - a NullPointerException at start: `Glu-Wap-Type` came from the JAD, not the JAR (manifest table);
  - "PNG decode failed": Glu builds Adam7-interlaced palette PNGs at run time (runtime decoder);
  - tick 0, field counts differ: the canvas's inherited game-class fields (oracle canvas chain);
  - tick 190: a private method called virtually reached a subclass method of the same signature
    (found by `bisect`'s native call comparison; J2Cpp qualifies private calls);
  - tick 219, identical calls: a CRC table packed in a string literal was cut at its first `\u0000`
    (J2Cpp literals with `\0` pass their length);
  - then 19,109 ticks identical over 6 seeds, gameplay reached.
