// Key and gamepad button codes shared by every host. Keyboard keys are Windows virtual-key numbers on
// every platform (the Android host translates its key codes to them), so a game's engine/game_input.h,
// settings.ini key names and bindings are the same everywhere. Gamepad buttons are XInput's masks; the
// Android host maps its gamepad key codes and axes onto them.
#pragma once

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
// The Windows virtual-key values the hosts and game_input.h use.
enum : int {
    VK_BACK = 0x08, VK_TAB = 0x09, VK_RETURN = 0x0D, VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12, VK_ESCAPE = 0x1B,
    VK_SPACE = 0x20, VK_PRIOR = 0x21, VK_NEXT = 0x22, VK_END = 0x23, VK_HOME = 0x24,
    VK_LEFT = 0x25, VK_UP = 0x26, VK_RIGHT = 0x27, VK_DOWN = 0x28, VK_INSERT = 0x2D, VK_DELETE = 0x2E,
    VK_NUMPAD0 = 0x60, VK_NUMPAD9 = 0x69, VK_MULTIPLY = 0x6A, VK_ADD = 0x6B, VK_SUBTRACT = 0x6D, VK_DECIMAL = 0x6E, VK_DIVIDE = 0x6F,
    VK_F1 = 0x70, VK_F12 = 0x7B, VK_F24 = 0x87,
    VK_LSHIFT = 0xA0, VK_RSHIFT = 0xA1, VK_LCONTROL = 0xA2, VK_RCONTROL = 0xA3, VK_LMENU = 0xA4, VK_RMENU = 0xA5,
    VK_OEM_1 = 0xBA, VK_OEM_PLUS = 0xBB, VK_OEM_COMMA = 0xBC, VK_OEM_MINUS = 0xBD, VK_OEM_PERIOD = 0xBE, VK_OEM_2 = 0xBF,
    VK_OEM_4 = 0xDB, VK_OEM_6 = 0xDD, VK_OEM_7 = 0xDE,
};
#endif

namespace j2mehost {

struct KeyName { const char* name; int vk; };
constexpr KeyName kKeyNames[] = {
    {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"SPACE", VK_SPACE}, {"ENTER", VK_RETURN},
    {"ESC", VK_ESCAPE}, {"TAB", VK_TAB}, {"BACKSPACE", VK_BACK}, {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"ALT", VK_MENU},
    {"LSHIFT", VK_LSHIFT}, {"RSHIFT", VK_RSHIFT}, {"LCTRL", VK_LCONTROL}, {"RCTRL", VK_RCONTROL},
    {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT},
    {"COMMA", VK_OEM_COMMA}, {"PERIOD", VK_OEM_PERIOD}, {"SLASH", VK_OEM_2}, {"SEMICOLON", VK_OEM_1}, {"QUOTE", VK_OEM_7},
    {"LBRACKET", VK_OEM_4}, {"RBRACKET", VK_OEM_6}, {"MINUS", VK_OEM_MINUS}, {"EQUALS", VK_OEM_PLUS},
};

// XInput's button masks, the triggers as two extra bits. The d-pad bits always steer; they are not bindable.
enum PadButton : unsigned {
    PadUp = 0x0001, PadDown = 0x0002, PadLeft = 0x0004, PadRight = 0x0008,
    PadA = 0x1000, PadB = 0x2000, PadX = 0x4000, PadY = 0x8000, PadLB = 0x0100, PadRB = 0x0200, PadStart = 0x0010, PadBack = 0x0020,
    PadLS = 0x0040, PadRS = 0x0080, PadLT = 0x10000, PadRT = 0x20000
};
struct PadName { const char* name; unsigned mask; };
constexpr PadName kPadNames[] = {{"A", PadA}, {"B", PadB}, {"X", PadX}, {"Y", PadY}, {"LB", PadLB}, {"RB", PadRB}, {"START", PadStart},
                                 {"BACK", PadBack}, {"LS", PadLS}, {"RS", PadRS}, {"LT", PadLT}, {"RT", PadRT}};

} // namespace j2mehost
