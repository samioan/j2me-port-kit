// The platform-independent half of a game host: settings and settings.ini, the in-game PC OPTIONS
// pages (runtime/midp.h's hostSetting* hooks), and the input layer that turns keyboard, gamepad and
// touch sources into phone key presses. host_win32.cpp, android/host_android.cpp and sdl/host_sdl.cpp
// (Linux, macOS, PS Vita) are the platform halves: windows, presentation, audio, files, and the platform:: hooks below.
//
// Input smoothing (the CONTROLS page), from the Prince of Persia ports:
// - NEWEST DIRECTION: of two opposite directions held at once the newest wins; the older one is
//   released to the game and pressed again if still held when the newer one ends (phone games serve
//   Left before Right and Down before Up, so a reversal otherwise waits for the old key to come up).
// - STICK SMOOTHING: the stick engages at the deadzone and lets go below 60% of it (a stick resting
//   near the edge does not flicker into double taps), and Left/Right own the wider sector (Up/Down
//   engage beyond 40 degrees from horizontal and stay down to 30), so running with the stick tilted
//   a little up does not jump.
// - TAP HOLD: a press is held for at least this many game ticks, so a tap shorter than a tick (a
//   touch button, a quick key) is still seen by a game that polls its keys once per tick.
// - INPUT BUFFER: game-side (tools/port_java/PortConfig.inputTick, see the PLAYBOOK); offered only
//   when the game's engine/game_host.h defines GAME_INPUT_BUFFER 1.
#pragma once
#include "engine_api.h"
#include "host_keys.h"

#include <cstdint>
#include <string>
#include <vector>

#if defined(__ANDROID__) && !defined(J2ME_HOST_MOBILE)
#define J2ME_HOST_MOBILE 1
#endif

namespace j2mehost {

// A touch button a game may place itself (game_input.h: #define GAME_TOUCH_BUTTONS and
// kTouchButtons[]). x, y: centre in the landscape screen (0..1); px, py: centre in the portrait
// controls area below the game; size: diameter relative to the default button.
struct TouchButtonDef {
    int action;
    const char* label;
    float x, y, px, py, size;
};

#include "game_input.h"

#ifdef J2ME_HOST_MOBILE
constexpr bool kMobile = true;
#else
constexpr bool kMobile = false;
#endif

constexpr int kBaseW = gameapi::kBaseWidth, kBaseH = gameapi::kBaseHeight;

enum Orientation { OrientAuto, OrientLandscape, OrientPortrait };
enum TouchMode { TouchAuto, TouchOn, TouchOff };
// GAME'S TOUCH CONTROLS: the on-screen buttons a touch game draws itself (GAME_OWN_TOUCH_CONTROLS).
enum GameTouch { GameTouchAuto, GameTouchShow, GameTouchHide };
enum class InputDevice { None, Keyboard, Pad, Touch };

struct Settings {
    // display
    int width = 0;            // logical width; 0 = follow the shape of the game area
    int fps = -1;             // -1 = display refresh rate, 0 = unlimited, kNativeFps = one frame per tick, otherwise the cap
    bool fullscreen = false;
    bool interpolation = true;
    bool integerScale = false;
    bool smooth = false;      // bilinear-like stretch instead of nearest neighbour
    int resolution3d = 0;     // HD 3D (a GPU host): 0 the window's resolution, 1 the original, 2..4 that multiple
    int antialias = 4;        // HD 3D multisampling: 0 off, 2, 4, 8
    bool showFps = false;
    bool pauseUnfocused = true; // like the phone: losing focus suspends the game and opens its pause menu
    int windowScale = 2;
    int orientation = OrientAuto; // mobile
    // audio
    int volume = 80;
    bool mute = false;
    // game
    std::string jar;          // last imported JAR (UTF-8 path)
    // keyboard and gamepad
    std::vector<int> keys[ActCount];
    unsigned pad[ActCount] = {};
    int deadzone = 40;        // percent of stick travel
    // controls
    bool newestDirection = true;
    bool stickSmoothing = true;
    int tapHold = 1;          // ticks; 0 = off
    bool inputBuffer = true;  // game-side, only with GAME_INPUT_BUFFER
    // touch (mobile)
    int touchMode = GAME_POINTER ? TouchOff : TouchAuto; // a touch game draws its own controls
    int gameTouch = GameTouchAuto; // the game's own touch controls: auto (hidden while ours are shown or a key or pad is used), show, hide
    int touchOpacity = 80;    // percent
    int touchSize = 100;      // percent of the default size
    bool floatingDpad = false; // the d-pad centres where the thumb lands
    bool haptics = true;
    std::string touchLayout[2]; // landscape, portrait: moved controls (TouchControls::serialize), empty = defaults
};

// ---------------------------------------------------------------- platform hooks
// Implemented by the platform half.
namespace platform {
double now();                          // seconds, monotonic
int displayRefresh();                  // Hz
void gameArea(int& width, int& height); // pixels the game picture may fill (the window, or the screen above the touch controls)
void setFullscreen(bool on);           // desktop
void applyOrientation();               // mobile
void applyVolume();
bool writeSettings(const std::string& text);
void touchEditLayout();                // mobile: start moving the touch controls (the options menu stays open beneath)
void touchLayoutChanged();             // mobile: settings.touchLayout or the size changed
}

// ---------------------------------------------------------------- state

extern Settings g_settings;
extern int g_logicalWidth;
// The platform's touch controls are on screen now (set by the mobile host every frame).
extern bool g_touchControlsShown;
// Whether the game should draw and use its own on-screen touch controls now (PortNative.gameTouchControls).
bool gameTouchControlsShown();
// The host draws the game's 3D on the GPU (runtime/hd3d.h) and the game has drawn 3D: the DISPLAY
// page offers 3D RESOLUTION and ANTI-ALIASING. Set by the platform half.
extern bool g_hd3dOffered;

void defaultBindings(Settings& s);
bool parseSettings(const std::string& text, Settings& s);
std::string formatSettings(const Settings& s);
bool saveSettings();                    // formatSettings + platform::writeSettings

int parseKey(const std::string& name);
std::string keyName(int vk);
std::string trim(const std::string& s);
std::string utf8(const wchar_t* text);  // game_host.h's wide strings
std::string upper(std::string s);

// The engine options the settings imply, and applying them.
gameapi::Options gameOptions();
int widthForArea(int width, int height);
void applyLogicalWidth();               // the game area changed shape (or the width setting changed)
void reconfigure();                     // interpolation or the input buffer changed

// Short messages over the picture.
void overlay(const std::string& text, double seconds = 2.5);
std::string overlayText();              // what to show now (overlay and fps counter), may be empty
void setFpsShown(double fps);
std::string describeFps();
std::string onOff(bool v);

// ---------------------------------------------------------------- settings pages
enum Page { PageDisplay, PageAudio, PageKeyboard, PageGamepad, PageControls, PageTouch };
int pageCount();
std::string pageName(int page);
bool capturing();
void cancelCapture();

// ---------------------------------------------------------------- input

struct PadState {
    unsigned buttons = 0;     // PadButton bits, d-pad and triggers included
    float lx = 0, ly = 0;     // left stick, -1..1, y up
};

// Keyboard: vk is a Windows virtual key. Returns false when nothing is bound to it.
bool keyDown(int vk);
void keyUp(int vk);
// Gamepad: the current state, once per frame; disconnected releases everything it held.
void padUpdate(const PadState& state);
void padDisconnected();
// Other sources (touch): id >= 1000, unique per source. action is an Action; a raw source sends a
// phone key code directly (the touch keypad).
void sourceAction(int id, bool down, int action);
void sourceRaw(int id, bool down, int midpCode);
void releaseAll();
// After every game tick (tap hold).
void afterTick();
InputDevice lastInputDevice();
void noteInputDevice(InputDevice d);
int codeFor(int action);
const char* touchLabel(int action);   // short label for an action's touch button

} // namespace j2mehost
