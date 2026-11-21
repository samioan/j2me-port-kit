# Engine families and which repo to copy from

`j2pk new` does not name an engine family: it reads the JAR's manifest (vendor, MIDlet class,
profile), every class's superclass (the canvas is whatever extends `Canvas`, `FullCanvas` or
`GameCanvas`) and the resource list, and prints them. The table below turns those signals into
"which port is closest", so you know where to look for a worked example (by grep, not by reading
whole files).

## Signals from the JARs of the existing ports

Measured with `kit/j2pk/new.py`'s `read_jar` on the JARs in the repos' `roms/` folders.

| Game | Vendor | MIDlet | Profile | Classes | Canvas base | Resources |
|---|---|---|---|---:|---|---:|
| PoP: The Sands of Time | Gameloft SA | `pop2.PrinceSOT` (package `pop2`) | MIDP-1.0 | 6 | `com.nokia.mid.ui.FullCanvas` | 19 |
| PoP: Warrior Within (N90) | Gameloft SA | `cMIDlet` | MIDP-2.0 | 5 | `FullCanvas` | 10 |
| PoP: The Two Thrones (N80) | Gameloft SA | `b` | MIDP-2.0 | 8 | `javax.microedition.lcdui.Canvas` | 27 |
| PoP: The Forgotten Sands (S8000, touch) | Gameloft SA | `GloftPP10` | MIDP-2.0 | 13 | `Canvas` | 33 |
| TES Travels: Oblivion | Superscape | `blt.Main` | MIDP-1.0 | 11 | `Canvas` | 112 |
| TES Travels: Stormhold | Vir2L Studios | `ESGame` | MIDP-1.0 | 13 | `FullCanvas` (two canvases) | 62 |
| TES Travels: Dawnstar | mob.ua | `ESGame` | MIDP-1.0 | 13 | `FullCanvas` | 6 |
| Blood+ (Sony Ericsson X1) | Glu Mobile | `GameMIDletBLOOD` | MIDP-2.0 | 23 | `Canvas` (`n` extends `s`) | 47 |
| God of War: Betrayal (S8000) | Glu Mobile LTD | | MIDP-1.0 | 7 | `Canvas` (`d`) | |
| Ratchet & Clank (2004) / s40v3a | Sony Pictures | | MIDP-2.0 | 7 / 10 | `Canvas` | |

## Families

| Family | Games | Recognize by | How they were ported | Copy from |
|---|---|---|---|---|
| Gameloft single-canvas (2003-2010) | the four Prince of Persia | vendor Gameloft; 5-13 classes in the default package (SoT: one package); one canvas doing all logic in `paint` or `run`; IGP ("get more games") resources in later builds | J2Cpp + the tick oracle, on this kit | `pop-tt-remastered` (keys, `hook` threads, widescreen kind A, PC options); `pop-fs-remastered` (touch, `services` threads, widescreen kind B, optimizer slot reuse) |
| Glu Mobile (optimized) | Blood+, God of War: Betrayal | vendor Glu; an optimizer that reuses local slots (hundreds of webs), folds always-null fields, drops unused field stores | J2Cpp + oracle on the kit (Blood+): `split_locals`, `narrowing --fix`, no hand fixes | `blood-plus-remastered` |
| Soul of Darkness | Soul of Darkness | its own repo; where the J2Cpp pipeline started | J2Cpp + oracle (`namespace sod` before the kit's neutral names) | `soul-of-darkness-remastered` (music levels tool, MusicDump oracle, save-writer overloads) |
| TES Travels (three studios) | Oblivion, Stormhold, Dawnstar | vendors Superscape, Vir2L, mob.ua; MIDP-1.0; Stormhold and Dawnstar share the `ESGame` MIDlet name | hand-written C++ engines per game | `tes-travels-remastered` |
| God of War: Betrayal | God of War: Betrayal | | older `java2cpp.py` translation and a hand-written runtime | `gow-betrayal-remastered` (plan 5b.4: whether to move it to J2Cpp + oracle) |
| Ratchet & Clank mobile | Going Mobile, Clone Home | | Going Mobile hand-written C++ (two builds); Clone Home older `java2cpp.py` | `rac-j2me-remastered` |
| Not J2ME | Shadowkey (N-Gage), Dungeon Hunter 2 (Android) | no JAR: an N-Gage SIS/app, an APK | native binary RE with Ghidra; JADX + Ghidra | `shadowkey-remastered`, `dh2-decomp` |

## Rules of thumb from the signals

- `FullCanvas` means the Nokia UI API: keys arrive as Nokia key codes, `DirectGraphics` draws
  transformed images; the kit's adapter and runtime cover it (SoT, WW).
- MIDP-2.0 with a plain `Canvas` and a touch handset in the JAR name: expect pointer events
  (`port.json` oracle `pointer`), a landscape layout computed from the screen size (FS).
- More than one canvas (Stormhold): pick the one the MIDlet shows for gameplay; `j2pk new` takes the
  first and lists the others.
- A MIDlet named `b` and classes named `a`-`h`: an obfuscated build; rename the main classes in
  `names.map` once you know them. Classes named like primitive codes need
  `typecode_class_prefix` (see `decompiler-artifacts.md`, 4).
- Since the kit's automatic fixes, every JAR in `pop roms` (the TES and R&C games that were
  hand-written engines included) reaches a compiling, narrowing-matched reference with no hand fix;
  approach 1 is worth trying first even for those families.
- A canvas extending `javax.microedition.lcdui.game.GameCanvas`: the runtime and the oracle
  adapter have it (`getGraphics`/`flushGraphics` on an off-screen buffer, `flushGraphics` ends the
  tick like `serviceRepaints`; `getKeyStates` from the key events the glue reports with
  `GameCanvas::keyEvent`). Devil May Cry (N80) uses it only as a Canvas.
- Several threads or a `Runnable` besides the canvas: decide `threads` early
  (`oracle-triage.md`, step 4).
