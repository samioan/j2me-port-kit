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

## Families

| Family | Games | Recognize by | How they were ported | Copy from |
|---|---|---|---|---|
| Gameloft single-canvas (2003-2010) | the four Prince of Persia | vendor Gameloft; 5-13 classes in the default package (SoT: one package); one canvas doing all logic in `paint` or `run`; IGP ("get more games") resources in later builds | J2Cpp + the tick oracle, on this kit | `pop-tt-remastered` (keys, `hook` threads, widescreen kind A, PC options); `pop-fs-remastered` (touch, `services` threads, widescreen kind B, optimizer slot reuse) |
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
- Several threads or a `Runnable` besides the canvas: decide `threads` early
  (`oracle-triage.md`, step 4).
