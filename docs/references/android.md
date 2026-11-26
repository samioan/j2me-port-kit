# Android

A port builds for Android from the same `<id>/port/gen` as the Windows build. Only the host
differs: `kit/host/android/host_android.cpp` (a NativeActivity through `android_native_app_glue`)
and its Java half `kit/android/java/org/j2mekit/host/J2meActivity.java`. Settings, the in-game
options pages and the input layer are `kit/host/host_core.cpp`, shared with Windows, so every
PC option exists on Android and settings.ini has the same format.

## Building

`j2pk new` renders `<id>/android` (older ports: `j2pk sync`). It needs the Android SDK with NDK
27.2.12479018 and CMake 3.22.1 (Android Studio > SDK Manager > SDK Tools, or `sdkmanager`),
Gradle 8.9+ (a wrapper in `<id>/android`, `gradle` on PATH, or unpacked beside the SDK) and a JDK
17+; `j2pk android` finds each of them.

    j2pk translate
    j2pk android              # <id>/port/dist/<exe>-debug.apk
    j2pk android --install    # and adb install -r
    j2pk android --release    # signed with the debug key until app/build.gradle has a release key

Before sharing builds, set your own `applicationId` (it also owns the saves) and a release key.

The APK carries no game data. On the first start the player picks their JAR with the system file
picker; it is copied to the app's files, checked for the required resources and its SHA-256 (another
build with the same layout is offered with a warning, like the Windows launcher). `--with-jar`
bundles `roms/<jar>` into the APK as `assets/game.jar`: for your own devices only.

Files (app-private): `files/settings.ini`, `files/saves/` (the record stores), `files/game.jar`.

### What the generated code needs from Clang

The NDK compiles with Clang, which is stricter than MSVC. J2Cpp names a static method that has
the same name and signature as an instance method in its class family `s_<name>_<sig>` (bytecode
allows the pair; MSVC accepts the C++ that results, GCC and Clang do not): re-run `j2pk translate`
after updating the kit. A Linux GCC build of Blood+'s checker (the thread-based fibers and the
font hooks below) reproduced the Windows state hashes exactly over 600 scripted ticks.

## How it runs

- The game thread and its service threads are fibers (`host/fiber.cpp`): native fibers on Windows,
  elsewhere threads that hand over to each other, so exactly one runs at a time as before. Any of
  them may call Java (sound, fonts): the host attaches threads to the VM on first use.
- Fonts: `hostFontMetrics` / `hostGlyph` (runtime/midp.h, non-Windows) rasterize with `Paint`
  without anti-aliasing, like the phone's bitmap fonts. `fontConfigure`'s face falls back to the
  system sans-serif when Android has no such font.
- Music and sounds: MIDI files play as they are, Nokia ringing tones are converted to MIDI
  (`writeMidiFile`), WAV as is, all through `MediaPlayer` (Android's built-in synthesizer).
- The picture is a GLES2 texture, scaled like on Windows (WHOLE PIXELS, SOFT SCALING), presented at
  the display's refresh with SMOOTH MOTION's in-between frames; FRAME RATE offers display, original
  and 30.
- Lifecycle: losing the window or focus is the phone's `hideNotify` (PAUSE IN BACKGROUND), coming
  back `showNotify`; settings are saved on pause.

## Controls

### Gamepads and keyboards

Android gamepad buttons map to the XInput names by position (A bottom, B right, X left, Y top,
LB/RB, LT/RT as buttons or axes, START, BACK = Select, LS/RS), so the GAMEPAD page, its remapping
(PRESS A BUTTON) and `[gamepad]` in settings.ini are the same as on Windows. The d-pad (keys or hat
axes) and the left stick always steer, with the CONTROLS page's smoothing. Physical keyboards use
the KEYBOARD page (Android key codes are translated to the same key names). The system Back gesture
is Esc: whatever Esc is bound to (pause by default), and it leaves the touch layout editor.

### Touch

TOUCH page:

| Entry | Values |
|---|---|
| TOUCH CONTROLS | AUTO (shown after a touch, hidden while a gamepad or keyboard is used), ON, OFF |
| GAME'S TOUCH CONTROLS | only for a game that draws its own (below): AUTO, SHOW, HIDE |
| OPACITY | 10-100% (default 80%; a held control is always at full strength) |
| SIZE | 50-200% |
| DIRECTION PAD | FIXED, or FLOATING (centres where the thumb lands in its half of the screen) |
| VIBRATION | a haptic tick per press |
| EDIT LAYOUT | the layout editor (below); DONE or Back saves |
| RESET LAYOUT | the defaults for both orientations |

These entries are host settings like the others: the game's own menu (the port's PortMenu) draws
them, so the options look like the rest of the game. Only the touch controls are the kit's own UI.

The controls are a d-pad (eight directions; a finger may roll between them), the face buttons, both
softkeys (the phone's left and right softkeys, raw), 123, which opens the phone keypad (1-9, *, 0, #,
with the handset's letters) for games that read digits, and a pause button (ActPause, whatever the
game's pause is). A finger can slide from one button onto another.

They look the same in every game (`touch_controls.cpp` builds them from a few shapes, the host
draws them: `host_android.cpp`'s shape shader): smoked-glass discs and pills with a light rim and a
soft shadow, labels in the system's medium sans in capitals, and one amber accent for whatever is
held right now (it also shrinks a little and gives the haptic tick). The d-pad lights the wedge of the
direction held and its thumb rest follows the finger. A button named after a phone key (`KEY 0`, `*`)
shows the key's glyph large; other labels shrink to fit. Softkeys named MENU, BACK or PAUSE get an
icon; unnamed ones read LEFT and RIGHT.

Layout editor: the picture dims under a dot grid. Drag a control to move it (it snaps to the grid,
and to another control's centre line, shown in amber); pinch it, or use the −/+ chip under the
selected control, to resize it; the badge on its corner hides it (hidden controls take no touches;
the badge brings them back). UNDO steps back through this session's changes, RESET puts this
orientation's defaults back, DONE saves. Saved per orientation as `id:x,y,scale[,1]` (1 = hidden).

Without
`GAME_TOUCH_BUTTONS` the face buttons are up to four bindable actions that send different keys in
play; a game chooses its own in `game_input.h`:

```cpp
#define GAME_TOUCH_BUTTONS
constexpr TouchButtonDef kTouchButtons[] = {
    // action, label, landscape x, y (0..1 of the screen), portrait x, y (0..1 of the area below the picture), size
    {ActFire, "ATTACK", 0.90f, 0.78f, 0.84f, 0.60f, 1.3f},
    {ActAlt, "BLOOD", 0.77f, 0.87f, 0.64f, 0.78f, 1.0f},
};
#define GAME_TOUCH_SOFT_LEFT "MENU"
#define GAME_TOUCH_SOFT_RIGHT "PAUSE"
```

### Orientation

DISPLAY > ORIENTATION: AUTO (follows the device and the user's rotation lock), LANDSCAPE, PORTRAIT.
Rotating moves the controls with the screen, each orientation with its own layout:

- Landscape: the picture fills the screen (AUTO width widens it where the port supports
  widescreen) and the controls lie over it, d-pad bottom left, buttons bottom right, softkeys in the
  top corners.
- Portrait: the picture sits at the top at full width (at most 62% of the height) and the controls
  fill the area below it, softkeys right under the picture, like the handset's keypad under its
  screen. With touch controls OFF the picture is centred instead.

### Games that draw their own touch controls

Touch games (`GAME_POINTER 1`: Assassin's Creed, NOVA, Asphalt 6, Gangstar Rio) draw their own
on-screen buttons in the picture. They also read keys, so the kit's controls can play them, and then
the game's buttons only cover the picture. GAME'S TOUCH CONTROLS:

- AUTO (default): hidden while the kit's touch controls are on screen, or while a keyboard or gamepad
  is used; back after a touch on the picture with the kit's controls off (or a click on Windows).
- SHOW, HIDE: always, never.

The kit cannot tell which of a game's draws are its buttons, so each port marks them: its
`tools/port_patches.py` wraps the code that draws the buttons, and the code that hit-tests touches
against them, in `if (PortNative.gameTouchControls())`, and `game_host.h` sets
`GAME_OWN_TOUCH_CONTROLS 1`, which shows the entry (TOUCH page on Android, CONTROLS on Windows and
SDL) and `game_touch_controls=` in settings.ini. Hide the hit tests too, or a tap on an invisible
button still acts. `PortNative.gameTouchControls()` is true in the oracle (the Java stub) and the
checker, so the patched build stays identical to the original there.

## Not yet

- Games that read the touch screen themselves (`GAME_POINTER 1` in `game_host.h`): a finger on
  the picture that is not on a touch control is the phone's touch screen (one finger at a time,
  in screen pixels); TOUCH CONTROLS default to OFF for them, since such games draw their own. On
  Windows the left mouse button is the touch screen. Not yet tried on a device.
- The menu entry is still called what the port's `PortMenu` calls it ("PC OPTIONS").
- GAME'S TOUCH CONTROLS: no port sets `GAME_OWN_TOUCH_CONTROLS` yet (each needs its patch). The new
  look of the touch controls is checked by `host_input_test` and by rendering their shape list on a
  PC; not yet on a device.
- Verified so far: the Windows build, the shared core's tests (`host_input_test`), a Linux build of
  the engine, and Blood+'s APK built with NDK r27 for arm64-v8a, armeabi-v7a and x86_64 (no Clang
  warnings). Not yet run on a device or emulator.

## Dual-screen handhelds (AYN Thor and similar)

The Thor has a 6" 1080p main screen, a 3.92" touch screen below it and built-in controls; other
dual-screen Android devices (phones with cover screens, foldables, a phone plus an external display)
raise the same questions. The kit already does part of it: AUTO touch controls hide while the
built-in gamepad is used, and the touch layout is relative to a "controls area", which a second
screen could simply be. Ideas, roughly in order of value for J2ME games:

1. **The handset's keypad on the second screen.** The game on the top screen at full size, and on
   the bottom screen the phone's own controls: softkeys, d-pad, the 3x4 keypad, with the game's
   labels. J2ME games were designed around exactly this split (screen above, keypad below), and it
   frees the main screen of overlays. Implementation: when Android reports a second display
   (`DisplayManager.getDisplays(DISPLAY_CATEGORY_PRESENTATION)`), `J2meActivity` opens a
   `Presentation` with a `SurfaceView` there; the host gets a second EGL surface, draws
   `touch::Controls` into it with the whole display as the controls area, and receives that view's
   touches through JNI. A setting SECOND SCREEN: OFF / KEYPAD / SWAP (game below, keypad above).
2. **Options and help on the second screen.** PC OPTIONS, the key map and the F1 help shown on the
   bottom screen while the game keeps running on top; changing a setting no longer covers the game.
3. **A handset skin.** The original phone (N-Gage, N90, the X1's slider) drawn around the bottom
   keypad, its keys clickable: nostalgia that is also the most readable key map. Per-game art,
   so only for ports that ship it (no manufacturer artwork in the kit).
4. **Original and widescreen side by side.** The top screen shows the widened world, the bottom the
   original 4:3 or portrait crop with the HUD: useful while developing widescreen patches (the
   oracle compares the original layout), less so for play.
5. **Second-screen HUD for games that draw one.** Port patches could move a game's HUD band (map,
   inventory, score) to the bottom screen through a new `PortNative.layerSecond()` marker, the way
   `layerScreen` labels HUD draws for interpolation today; the top screen gets the whole height for
   the world.
6. **Launch on a chosen display.** Simplest of all: `ActivityOptions.setLaunchDisplayId` lets the
   player start the game on either screen, and the other keeps the Android launcher, a guide or a
   video.

Items 1 and 2 need only host work (the engine is untouched, the oracle unaffected); 3-5 need per-game
art or patches.
