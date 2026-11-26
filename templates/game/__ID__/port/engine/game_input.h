// @@TITLE@@'s controls for the kit's hosts (kit/host/host_core.h includes this inside namespace
// j2mehost, after host_keys.h's VK_* keys and Pad* buttons): the actions (the four directions first,
// and ActPause, the one action Esc may be rebound to), their settings names and menu labels, default
// bindings, the phone key each sends, and the F1 help text. Windows and Android share all of it.
//
// TODO: name the actions after what the game does with each key (see kit/docs/PLAYBOOK.md, controls).
//
// Touch (Android): without GAME_TOUCH_BUTTONS the host shows a d-pad, up to four buttons for the
// bindable actions that send different keys in play, both softkeys, a phone keypad and a pause
// button (ActPause). To choose the buttons, their labels and places (x, y: landscape screen 0..1;
// px, py: the portrait area below the picture; size: 1 = the default button):
//   #define GAME_TOUCH_BUTTONS
//   constexpr TouchButtonDef kTouchButtons[] = {{ActFire, "FIRE", 0.90f, 0.78f, 0.84f, 0.60f, 1.3f}, ...};
//   #define GAME_TOUCH_SOFT_LEFT "MENU"   // the softkeys' labels
//   #define GAME_TOUCH_SOFT_RIGHT "PAUSE"
#pragma once

enum Action { ActUp, ActDown, ActLeft, ActRight, ActFire, ActAlt, ActStar, ActPound, ActConfirm, ActPause, ActBack, ActSoftLeft, ActCount };
constexpr int kFirstButtonAction = ActFire; // gamepad-bindable actions start here (the d-pad and stick always steer)
const char* const kActionNames[ActCount] = {"up", "down", "left", "right", "fire", "alt", "star", "pound", "confirm", "pause", "back", "left_softkey"};
const char* const kActionLabels[ActCount] = {"UP", "DOWN", "LEFT", "RIGHT", "FIRE", "KEY 0", "KEY *", "KEY #", "CONFIRM",
                                             "PAUSE", "BACK", "LEFT SOFTKEY"};

inline void gameDefaultBindings(std::vector<int> (&keys)[ActCount], unsigned (&pad)[ActCount]) {
    keys[ActUp] = {VK_UP, 'W'};
    keys[ActDown] = {VK_DOWN, 'S'};
    keys[ActLeft] = {VK_LEFT, 'A'};
    keys[ActRight] = {VK_RIGHT, 'D'};
    keys[ActFire] = {VK_SPACE, 'J', VK_CONTROL};
    keys[ActAlt] = {'K'};
    keys[ActStar] = {'Q'};
    keys[ActPound] = {'E'};
    keys[ActConfirm] = {VK_RETURN};
    keys[ActPause] = {VK_ESCAPE};
    keys[ActBack] = {VK_BACK};
    keys[ActSoftLeft] = {VK_TAB};
    pad[ActFire] = PadA | PadRT;
    pad[ActAlt] = PadX;
    pad[ActStar] = PadY;
    pad[ActPound] = PadB;
    pad[ActPause] = PadStart;
    pad[ActBack] = PadBack;
}

// Desktop action -> phone key, depending on what the game is showing (ctx = gameapi::inputContext():
// 0 menus, 1 gameplay; engine_glue.cpp decides).
inline int gameKeyFor(Action a, int ctx) {
    (void)ctx; // TODO: keys that mean something else in gameplay (ctx == 1) than in menus
    switch (a) {
        case ActUp: return gameapi::KeyUp;
        case ActDown: return gameapi::KeyDown;
        case ActLeft: return gameapi::KeyLeft;
        case ActRight: return gameapi::KeyRight;
        case ActFire: return gameapi::KeyFire;
        case ActAlt: return gameapi::Key0;
        case ActStar: return gameapi::KeyStar;
        case ActPound: return gameapi::KeyPound;
        case ActConfirm: return gameapi::KeyFire;
        case ActPause: return gameapi::KeySoftRight; // TODO: the game's pause softkey
        case ActBack: return gameapi::KeySoftRight;
        case ActSoftLeft: return gameapi::KeySoftLeft;
        default: return 0;
    }
}

constexpr const char* kControlsHelp =
    "Move: arrows / WASD   Fire: Space / J / Ctrl   0: K   *: Q   #: E\n"
    "Select: Enter   Pause: Esc   Back: Backspace   Left softkey: Tab   Phone keypad: 0-9\n"
    "Gamepad: A / RT fire, X 0, Y *, B #, Start pause, Back back\n";
