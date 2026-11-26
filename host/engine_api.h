// Host-facing interface of the translated engine. Deliberately free of generated headers so the
// platform layer (and <windows.h>) never meets the game's identifiers.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "game_host.h"

// GAME_INPUT_BUFFER (game_host.h): 1 once the port's tools/port_java/PortConfig has inputBuffer and
// inputTick (docs/PLAYBOOK.md, controls); the host then offers INPUT BUFFER and sets Options.inputBuffer.
#ifndef GAME_INPUT_BUFFER
#define GAME_INPUT_BUFFER 0
#endif
// GAME_POINTER (game_host.h): 1 for a touch game; the glue then defines pointerPressed/Dragged/Released.
#ifndef GAME_POINTER
#define GAME_POINTER 0
#endif
// GAME_OWN_TOUCH_CONTROLS (game_host.h): 1 once the port's patches ask PortNative.gameTouchControls()
// before drawing and hit-testing the game's own on-screen buttons; the host then offers GAME'S TOUCH CONTROLS.
#ifndef GAME_OWN_TOUCH_CONTROLS
#define GAME_OWN_TOUCH_CONTROLS 0
#endif

namespace gameapi {

// Nokia key codes the game reads in keyPressed/keyReleased.
enum Key : int {
    KeyUp = -1, KeyDown = -2, KeyLeft = -3, KeyRight = -4, KeyFire = -5, KeySoftLeft = -6, KeySoftRight = -7,
    Key0 = 48, Key1, Key2, Key3, Key4, Key5, Key6, Key7, Key8, Key9, KeyStar = 42, KeyPound = 35
};

struct Frame {
    const std::uint32_t* pixels = nullptr; // 0xAARRGGBB, top-down
    int width = 0, height = 0;
};

// kBaseWidth, kBaseHeight: the original handset's screen (the game's engine/game_host.h); the port widens it.
// Options are values the port patches read (tools/port_java/PortConfig.java). Vanilla builds ignore them.

struct Options {
    int screenWidth = kBaseWidth; // logical width; height is always kBaseHeight
    bool interpolation = false; // record draw calls so renderInterpolated can present between ticks
    bool optionsMenu = false;   // add the OPTIONS entry to the game's menus (set before start)
    bool inputBuffer = false;   // PC input buffer (PortConfig.inputTick): changes play, so off for the checker
};

void configure(const Options& options);
void start(std::int64_t randomSeed, bool fixedSeed);
void tick();                   // run the game thread until its next frame (or 100 ms of its clock)
double tickSeconds();          // game-clock length of the tick just run (about 71 ms in play)
Frame frame();
void keyPressed(int midpKey);
void keyReleased(int midpKey);
// Touch, in the game's screen pixels (kBaseWidth x kBaseHeight); the host maps window coordinates.
// Called only when GAME_POINTER is 1 (glue made before it does not define them).
void pointerPressed(int x, int y);
void pointerDragged(int x, int y);
void pointerReleased(int x, int y);
void hideNotify();
void showNotify();
bool finished();               // the game reached its exit state
// A Form or Alert is current (midp.h Screen; defined by the kit's engine_sched.cpp): the host types
// characters into it instead of sending the bound phone keys.
bool textEntryActive();
void shutdown();               // MIDlet.destroyApp: flush the save record

// Introspection used by the host UI, tests and the equivalence checker.
int gameState();
int levelIndex();
bool inGameplay();
// 0 = menus/prompts, 1 = free gameplay; a game may add its own (a prompt over play) for game_input.h.
int inputContext();
std::uint64_t stateHash();
std::string describeState();
void dumpState(std::vector<std::string>& lines);

// Render-only interpolation support (port builds).
bool renderInterpolated(double alpha);

// "size style height ascent w0..w255" per line, for the oracle's Font (after start()).
std::string fontMetrics();

} // namespace gameapi
