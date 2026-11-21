# Linux, macOS and PS Vita

A port builds for Linux, macOS and the PS Vita from the same `<id>/port/gen` and the same
`<id>/port/CMakeLists.txt` as the Windows build: `add_j2me_port()` (`kit/cmake/j2me_port.cmake`)
uses the Win32 host and launcher with MSVC and the SDL2 host with any other toolchain
(`kit/cmake/j2me_sdl.cmake`). Only the host differs:

| File | What |
|---|---|
| `kit/host/sdl/host_sdl.cpp` | window (the whole screen on the Vita), scaling, timing, keyboard, gamepads, pointer, JAR and saves |
| `kit/host/sdl/ft_fonts.cpp` | the MIDP fonts through FreeType (monochrome, like GDI's non-antialiased text) and the overlay text |
| `kit/host/soft_synth.cpp` | a General MIDI software synthesizer and WAV player (these systems have no MIDI synthesizer to call) |
| `kit/host/host_core.cpp` | settings, settings.ini, the PC OPTIONS pages and the input layer: shared with Windows and Android |

There is no launcher on these platforms: the game finds or asks for the JAR itself.

## Building

Translate first (`j2pk translate`), as for every build.

### Linux and macOS: `j2pk desktop`

    j2pk desktop              # Release build in <id>/port/build-linux (macOS: build-macos), and its tests
    j2pk desktop --package    # and <id>/port/dist/<exe>-linux-x86_64.tar.gz (macOS: <exe>-macos-<arch>.zip)
    j2pk desktop --run        # and start it with roms/<jar>

Needs CMake, a C++17 compiler, SDL2 2.0.10+ and FreeType:

- Debian/Ubuntu: `sudo apt install cmake g++ libsdl2-dev libfreetype-dev`
- Fedora: `sudo dnf install cmake gcc-c++ SDL2-devel freetype-devel`; Arch: `sudo pacman -S cmake gcc sdl2 freetype2`
- macOS: `brew install cmake sdl2 freetype` (and `dylibbundler` for packages that carry their dylibs)

On Windows `j2pk desktop` runs itself inside WSL (`wsl --install`, then the Ubuntu packages above
and `python3`): the result is a Linux build. A Mac build needs a Mac.

By hand: `cmake -S <id>/port -B <id>/port/build-linux -DCMAKE_BUILD_TYPE=Release && cmake --build <id>/port/build-linux`.

### PS Vita: `j2pk vita`

    j2pk vita                 # <id>/port/dist/<exe>.vpk
    j2pk vita --with-jar      # with roms/<jar> inside as game.jar: your own console only, never share it
    j2pk vita --font FILE     # the TTF the VPK carries

Needs [VitaSDK](https://vitasdk.org) (Linux, macOS or WSL) with `$VITASDK` set and its SDL2 and
FreeType packages: `vdpm sdl2 freetype`. The build is `add_j2me_port()` with
`-DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake`; `vita_create_self` and
`vita_create_vpk` make the VPK. Install it with VitaShell on a console with HENkaku/Ensō.

- Title id: port.json `"vita_title_id"` (four capitals and five digits, `ABCD12345`); default:
  four letters of the id and five digits of its hash. Two ports with the same id would collide;
  set your own before sharing a VPK.
- Version: `GAME_VERSION`'s first two numbers (`01.00` for 1.0.x).
- LiveArea: `<id>/port/vita/sce_sys/` goes into the VPK as `sce_sys/` when present: `icon0.png`
  (128x128), `livearea/contents/bg.png` (840x500), `livearea/contents/startup.png` (280x158),
  `livearea/contents/template.xml`. The Vita wants 8-bit indexed (palette) PNGs. Without them
  the bubble shows the default icon. The PNGs are under `*.png` in the game's .gitignore: add
  `!<id>/port/vita/**/*.png` (j2pk new does) and keep nothing from the game in them.
- Font: the Vita's system fonts are not TTF, so the VPK carries one: `J2ME_VITA_FONT`
  (`--font`), `<id>/port/vita/font.ttf`, or the build machine's DejaVu Sans (its license allows
  redistribution; keep its LICENSE with packages you share). `font-bold.ttf` beside it, or
  DejaVu Sans Bold, is the bold face; otherwise bold is synthesized.
- More libraries for the final link (a FreeType built with HarfBuzz or Brotli):
  `-DJ2ME_VITA_EXTRA_LIBS="harfbuzz;brotlidec;brotlicommon"`.

## Files

| | Linux | macOS | PS Vita |
|---|---|---|---|
| settings.ini, saves | `~/.local/share/<kUserFolder>/` | `~/Library/Application Support/<kUserFolder>/` | `ux0:data/<kUserFolder>/` |
| the JAR | `--jar FILE`, a `*.jar` beside the program or in the user folder, the one chosen last time, else a file chooser (zenity or kdialog) | the same, also inside the .app's Resources and beside the .app; the Finder's chooser | any `*.jar` in `ux0:data/<kUserFolder>/`, else `game.jar` in the VPK |

A `settings.ini` beside the program takes precedence (not on the Vita), as on Windows. The JAR is
checked like the launcher does: the expected resources, then the SHA-256 (another build with the
same layout is offered with a warning). The command line is the Windows game's (`--help`).

## How it runs

- Picture: an SDL_Renderer streaming texture (ARGB8888, the engine's pixels as they are), scaled
  like on Windows (WHOLE PIXELS, SOFT SCALING), on the GPU (OpenGL/Metal/the Vita's GXM). Presented
  with vsync: DISPLAY frame rate follows the display, a cap skips refreshes, ORIGINAL shows each
  tick; SMOOTH MOTION's in-between frames as on Windows. HiDPI on macOS.
- Fibers: the thread-based fibers of `host/fiber.cpp` (exactly one runs at a time), as on Android.
- Fonts: FreeType renders the face the game configures (`fontConfigure`, Tahoma by default)
  monochrome and hinted. Lookup: `$J2ME_FONT` / `$J2ME_FONT_BOLD`, `font.ttf` / `font-bold.ttf`
  beside the program or in the user folder (the Vita: in the VPK), then the system (macOS ships
  Tahoma; Linux asks fontconfig, then DejaVu Sans, Liberation Sans, Noto Sans, FreeSans). The log
  names the files (`--log FILE`). Text widths differ from Windows where the face differs, which
  can move text the game lays out by width; the checker does not use host fonts, so the oracle is
  unaffected.
- Music and sounds: Standard MIDI Files and Nokia ringing tones (parsed by `runtime/host_midi.cpp`,
  as on Windows) play on the software synthesizer: a voice per General MIDI family (band-limited
  saw and square, triangle, sine, plucked and decaying shapes, low-passed), synthesized drums on
  channel 10, CC7/CC11/pan/sustain/pitch bend, 32 voices. WAV (PCM 8/16 bit) plays at its own
  rate. One sound at a time, like the Windows host. MUTE and VOLUME on the AUDIO page as usual.
- Focus: losing focus (or minimising) is the phone's `hideNotify` (PAUSE IN BACKGROUND), coming
  back `showNotify`; the Vita's suspend is the same.

## Controls

- Keyboard: SDL key codes are translated to the Windows virtual keys, so the KEYBOARD page,
  `[keys]` in settings.ini and the game's `game_input.h` bindings are the same. F1-F11 as on
  Windows; Alt+Enter (macOS also Ctrl+Cmd+F) is fullscreen, Cmd+Q quits on macOS.
- Gamepads: SDL_GameController, mapped to the XInput names by position (A bottom, B right, X left,
  Y top, LB/RB, LT/RT, START, BACK, LS/RS), so the GAMEPAD page and its remapping are Windows'.
  Hot-plugging works.
- PS Vita: the built-in controls are that gamepad: cross = A, circle = B, square = X, triangle = Y,
  L/R = LB/RB, START, SELECT = BACK, the left stick and the d-pad steer. No keyboard page entries
  matter there.
- Touch games (`GAME_POINTER 1`): the left mouse button, or one finger on a touch screen (the Vita's
  front panel), is the phone's touch screen, in screen pixels. The on-screen touch controls of the
  Android host are not drawn here.

## Verified, and not yet

- Linux (Ubuntu, GCC 15, SDL2 2.32, FreeType): Postal Babes builds without errors and with the
  kit's tests passing (engine without data, host input, the synthesizer); its checker's state
  hashes match the Windows build's over 300 ticks; the game starts with the JAR, writes its saves
  and settings, and exits cleanly. Glyphs render in all three styles.
- macOS: not built yet (the CMake is the Linux one plus a MACOSX_BUNDLE).
- PS Vita (VitaSDK with GCC 15, its SDL2 and FreeType packages): Postal Babes builds and links
  (`j2pk vita` in WSL) into a VPK with eboot.bin, param.sfo and both DejaVu faces. Not yet run on
  a console or in Vita3K. To check there: the thread fibers (`thread_local`, condition variables)
  under the Vita's newlib, the 192 MB newlib heap (`_newlib_heap_size_user` in host_sdl.cpp), audio
  at 48 kHz, and the frame time of bigger games on the Vita's CPU.
