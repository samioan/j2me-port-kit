// See host_core.h.
#include "host_core.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

namespace j2mehost {

Settings g_settings;
int g_logicalWidth = kBaseW;
bool g_hd3dOffered = false;
bool g_touchControlsShown = false;

bool gameTouchControlsShown() {
    if (!GAME_OWN_TOUCH_CONTROLS) return true;
    switch (g_settings.gameTouch) {
        case GameTouchShow: return true;
        case GameTouchHide: return false;
        default: {
            // AUTO: not while the kit's touch controls do the job, nor while a keyboard or gamepad plays
            if (g_touchControlsShown) return false;
            const InputDevice d = lastInputDevice();
            return d != InputDevice::Keyboard && d != InputDevice::Pad;
        }
    }
}

namespace {
std::string g_overlay;
double g_overlayUntil = 0;
double g_fpsShown = 0;
} // namespace

// ---------------------------------------------------------------- text

std::string trim(const std::string& s) {
    std::size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string utf8(const wchar_t* text) {
    std::string out;
    for (const wchar_t* p = text; p && *p; ++p) {
        std::uint32_t c = static_cast<std::uint32_t>(*p);
        if (sizeof(wchar_t) == 2 && c >= 0xd800 && c < 0xdc00 && p[1] >= 0xdc00 && p[1] < 0xe000) {
            c = 0x10000 + ((c - 0xd800) << 10) + (static_cast<std::uint32_t>(p[1]) - 0xdc00);
            ++p;
        }
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) { out += static_cast<char>(0xc0 | c >> 6); out += static_cast<char>(0x80 | (c & 0x3f)); }
        else if (c < 0x10000) { out += static_cast<char>(0xe0 | c >> 12); out += static_cast<char>(0x80 | ((c >> 6) & 0x3f)); out += static_cast<char>(0x80 | (c & 0x3f)); }
        else { out += static_cast<char>(0xf0 | c >> 18); out += static_cast<char>(0x80 | ((c >> 12) & 0x3f)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3f)); out += static_cast<char>(0x80 | (c & 0x3f)); }
    }
    return out;
}
namespace {
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, sep)) if (!trim(item).empty()) out.push_back(trim(item));
    return out;
}
int toInt(const std::string& v) { return std::atoi(v.c_str()); }
} // namespace

int parseKey(const std::string& raw) {
    std::string n = upper(trim(raw));
    if (n.size() == 1 && ((n[0] >= 'A' && n[0] <= 'Z') || (n[0] >= '0' && n[0] <= '9'))) return n[0];
    if (n.size() >= 2 && n[0] == 'F' && std::isdigit(static_cast<unsigned char>(n[1]))) {
        int f = std::atoi(n.c_str() + 1);
        if (f >= 1 && f <= 24) return VK_F1 + f - 1;
    }
    if (n.rfind("NUMPAD", 0) == 0 && n.size() == 7 && std::isdigit(static_cast<unsigned char>(n[6]))) return VK_NUMPAD0 + (n[6] - '0');
    for (const auto& k : kKeyNames) if (n == k.name) return k.vk;
    return 0;
}
std::string keyName(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "NUMPAD" + std::to_string(vk - VK_NUMPAD0);
    for (const auto& k : kKeyNames) if (vk == k.vk) return k.name;
    return "";
}

// ---------------------------------------------------------------- settings.ini

void defaultBindings(Settings& s) { gameDefaultBindings(s.keys, s.pad); }

bool parseSettings(const std::string& text, Settings& s) {
    std::stringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { section = upper(trim(line.substr(1, line.find(']') - 1))); continue; }
        std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        std::string lv = upper(value);
        if (section == "KEYBOARD" || section == "GAMEPAD") {
            for (int a = 0; a < ActCount; ++a) {
                if (key != kActionNames[a]) continue;
                if (section == "KEYBOARD") {
                    s.keys[a].clear();
                    for (const auto& k : split(value, ',')) if (int vk = parseKey(k)) s.keys[a].push_back(vk);
                } else {
                    s.pad[a] = 0;
                    for (const auto& k : split(lv, ',')) for (const auto& p : kPadNames) if (k == p.name) s.pad[a] |= p.mask;
                }
            }
            if (section == "GAMEPAD" && key == "deadzone") s.deadzone = std::clamp(toInt(value), 5, 95);
            continue;
        }
        if (section == "TOUCH") {
            if (key == "mode") s.touchMode = lv == "ON" ? TouchOn : lv == "OFF" ? TouchOff : TouchAuto;
            else if (key == "opacity") s.touchOpacity = std::clamp(toInt(value), 10, 100);
            else if (key == "size") s.touchSize = std::clamp(toInt(value), 50, 200);
            else if (key == "floating_dpad") s.floatingDpad = toInt(value) != 0;
            else if (key == "haptics") s.haptics = toInt(value) != 0;
            else if (key == "landscape") s.touchLayout[0] = value;
            else if (key == "portrait") s.touchLayout[1] = value;
            continue;
        }
        if (key == "width") s.width = lv == "AUTO" ? 0 : std::clamp(toInt(value), kBaseW, kBaseW * 4);
        else if (key == "fps") s.fps = lv == "DISPLAY" ? -1 : lv == "UNLIMITED" ? 0 : lv == "NATIVE" ? kNativeFps : std::clamp(toInt(value), 1, 1000);
        else if (key == "fullscreen") s.fullscreen = toInt(value) != 0;
        else if (key == "interpolation") s.interpolation = toInt(value) != 0;
        else if (key == "integer_scale") s.integerScale = toInt(value) != 0;
        else if (key == "smooth") s.smooth = toInt(value) != 0;
        else if (key == "resolution_3d") s.resolution3d = lv == "NATIVE" ? 0 : lv == "ORIGINAL" ? 1 : std::clamp(toInt(value), 2, 4);
        else if (key == "antialiasing") { const int a = toInt(value); s.antialias = a >= 8 ? 8 : a >= 4 ? 4 : a >= 2 ? 2 : 0; }
        else if (key == "orientation") s.orientation = lv == "LANDSCAPE" ? OrientLandscape : lv == "PORTRAIT" ? OrientPortrait : OrientAuto;
        else if (key == "volume") s.volume = std::clamp(toInt(value), 0, 100);
        else if (key == "mute") s.mute = toInt(value) != 0;
        else if (key == "show_fps") s.showFps = toInt(value) != 0;
        else if (key == "pause_on_focus_loss") s.pauseUnfocused = toInt(value) != 0;
        else if (key == "window_scale") s.windowScale = std::clamp(toInt(value), 1, 8);
        else if (key == "jar") s.jar = value;
        else if (key == "newest_direction") s.newestDirection = toInt(value) != 0;
        else if (key == "stick_smoothing") s.stickSmoothing = toInt(value) != 0;
        else if (key == "tap_hold") s.tapHold = std::clamp(toInt(value), 0, 3);
        else if (key == "input_buffer") s.inputBuffer = toInt(value) != 0;
        else if (key == "game_touch_controls") s.gameTouch = lv == "SHOW" ? GameTouchShow : lv == "HIDE" ? GameTouchHide : GameTouchAuto;
    }
    return true;
}

std::string formatSettings(const Settings& s) {
    static const char* const kOrient[] = {"auto", "landscape", "portrait"};
    static const char* const kTouch[] = {"auto", "on", "off"};
    std::ostringstream out;
    out << "; " << utf8(kTitle) << " settings. Delete this file to restore defaults.\n[display]\n";
    out << "; width: logical width in original pixels (height is always " << kBaseH << "). auto follows the screen shape;\n";
    out << ";        " << kWidthHelp << "\n";
    out << "width=" << (s.width == 0 ? std::string("auto") : std::to_string(s.width)) << "\n";
    out << "; fps: display (monitor refresh rate), unlimited, native (one frame per original tick) or a number.\n";
    out << "fps=" << (s.fps < 0 ? std::string("display") : s.fps == 0 ? std::string("unlimited") : s.fps == kNativeFps ? std::string("native") : std::to_string(s.fps)) << "\n";
    out << "; interpolation: draw in-between frames; the simulation always runs at the original rate.\n";
    out << "interpolation=" << (s.interpolation ? 1 : 0) << "\nfullscreen=" << (s.fullscreen ? 1 : 0) << "\ninteger_scale=" << (s.integerScale ? 1 : 0)
        << "\nsmooth=" << (s.smooth ? 1 : 0) << "\nwindow_scale=" << s.windowScale << "\nshow_fps=" << (s.showFps ? 1 : 0) << "\n";
    out << "; resolution_3d: the game's 3D drawn on the GPU at native (the window's pixels), 2, 3 or 4 times the\n";
    out << ";                screen, or original (the phone's pixels, stretched). antialiasing: 0, 2, 4 or 8 samples.\n";
    out << "resolution_3d=" << (s.resolution3d == 0 ? std::string("native") : s.resolution3d == 1 ? std::string("original") : std::to_string(s.resolution3d))
        << "\nantialiasing=" << s.antialias << "\n";
    if (kMobile) out << "; orientation: auto (follows the device), landscape or portrait.\norientation=" << kOrient[std::clamp(s.orientation, 0, 2)] << "\n";
    out << "\n[audio]\nvolume=" << s.volume << "\nmute=" << (s.mute ? 1 : 0) << "\n";
    out << "\n[game]\npause_on_focus_loss=" << (s.pauseUnfocused ? 1 : 0) << "\n";
    if (!s.jar.empty()) out << "jar=" << s.jar << "\n";
    out << "\n[controls]\n";
    out << "; newest_direction: of two opposite directions held, the newest wins (0 = the game's own order).\n";
    out << "newest_direction=" << (s.newestDirection ? 1 : 0) << "\n";
    out << "; stick_smoothing: the stick lets go below 60% of the deadzone and Left/Right own the wider sector.\n";
    out << "stick_smoothing=" << (s.stickSmoothing ? 1 : 0) << "\n";
    out << "; tap_hold: a press lasts at least this many game ticks (0-3), so short taps are not lost.\n";
    out << "tap_hold=" << s.tapHold << "\n";
#if GAME_INPUT_BUFFER
    out << "; input_buffer: an action pressed while the game cannot act on it still counts a few ticks later. 0 = original timing.\n";
    out << "input_buffer=" << (s.inputBuffer ? 1 : 0) << "\n";
#endif
#if GAME_OWN_TOUCH_CONTROLS
    out << "; game_touch_controls: the game's own on-screen buttons. auto hides them while the touch controls are shown\n";
    out << ";                      or a keyboard or gamepad is used; show or hide.\n";
    out << "game_touch_controls=" << (s.gameTouch == GameTouchShow ? "show" : s.gameTouch == GameTouchHide ? "hide" : "auto") << "\n";
#endif
    out << "\n[keyboard]\n; Comma separated keys: letters, digits, LEFT RIGHT UP DOWN SPACE ENTER ESC TAB BACKSPACE SHIFT CTRL ALT F1..F12 NUMPAD0..9\n";
    out << "; Digits 0-9 and numpad always act as the phone keypad too (numpad * and / are the * and # keys).\n";
    for (int a = 0; a < ActCount; ++a) {
        out << kActionNames[a] << "=";
        for (std::size_t i = 0; i < s.keys[a].size(); ++i) out << (i ? "," : "") << keyName(s.keys[a][i]);
        out << "\n";
    }
    out << "\n[gamepad]\n; Buttons: A B X Y LB RB LT RT START BACK LS RS (Xbox names; on Android the same positions).\n";
    out << "; The d-pad and left stick always steer.\n";
    for (int a = kFirstButtonAction; a < ActCount; ++a) {
        out << kActionNames[a] << "=";
        bool first = true;
        for (const auto& p : kPadNames) if (s.pad[a] & p.mask) { out << (first ? "" : ",") << p.name; first = false; }
        out << "\n";
    }
    out << "deadzone=" << s.deadzone << "\n";
    if (kMobile) {
        out << "\n[touch]\n; mode: auto (shown after a touch, hidden while a gamepad or keyboard is used), on or off.\n";
        out << "mode=" << kTouch[std::clamp(s.touchMode, 0, 2)] << "\nopacity=" << s.touchOpacity << "\nsize=" << s.touchSize
            << "\nfloating_dpad=" << (s.floatingDpad ? 1 : 0) << "\nhaptics=" << (s.haptics ? 1 : 0) << "\n";
        out << "; Moved controls per orientation (PC OPTIONS > TOUCH > EDIT LAYOUT); empty = the defaults.\n";
        out << "landscape=" << s.touchLayout[0] << "\nportrait=" << s.touchLayout[1] << "\n";
    }
    return out.str();
}

bool saveSettings() { return platform::writeSettings(formatSettings(g_settings)); }

// ---------------------------------------------------------------- engine options

gameapi::Options gameOptions() {
    gameapi::Options o;
    o.screenWidth = g_logicalWidth;
    o.interpolation = g_settings.interpolation;
    o.inputBuffer = GAME_INPUT_BUFFER && g_settings.inputBuffer;
    return o;
}

int widthForArea(int cw, int ch) {
    if (g_settings.width != 0) return g_settings.width;
    if (cw <= 0 || ch <= 0) return kBaseW;
    int widest = kBaseW;
    for (int w : kWidthChoices) widest = std::max(widest, w);
    int w = static_cast<int>(std::lround(double(kBaseH) * cw / ch));
    w = std::clamp(w, kBaseW, widest);
    return w & ~1;
}

void applyLogicalWidth() {
    int cw = 0, ch = 0;
    platform::gameArea(cw, ch);
    const int w = widthForArea(cw, ch);
    if (w != g_logicalWidth) {
        g_logicalWidth = w;
        gameapi::configure(gameOptions());
    }
}

void reconfigure() { gameapi::configure(gameOptions()); }

// ---------------------------------------------------------------- overlay

void overlay(const std::string& text, double seconds) {
    g_overlay = text;
    g_overlayUntil = platform::now() + seconds;
}
void setFpsShown(double fps) { g_fpsShown = fps; }
std::string overlayText() {
    std::string text;
    if (platform::now() < g_overlayUntil) text = g_overlay;
    if (g_settings.showFps) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.0f fps", g_fpsShown);
        text = text.empty() ? buf : text + "   " + buf;
    }
    return text;
}
std::string describeFps() {
    if (g_settings.fps < 0) return "display refresh (" + std::to_string(platform::displayRefresh()) + " Hz)";
    if (g_settings.fps == 0) return "unlimited";
    if (g_settings.fps == kNativeFps) return "native (one frame per tick, original cadence)";
    return std::to_string(g_settings.fps) + " fps";
}
std::string onOff(bool v) { return v ? "ON" : "OFF"; }

// ---------------------------------------------------------------- settings pages

namespace {
enum Entry {
    EWidth, EFps, ESmooth, EFullscreen, EOrientation, EWholePixels, ESoftScaling, EResolution3d, EAntialias, EFpsCounter, EPauseBg,
    EVolume, EMute,
    EKey, EResetKeys,
    EPad, EDeadzone, EResetPad,
    ENewest, EStick, ETapHold, EInputBuffer,
    ETouchMode, EGameTouch, ETouchOpacity, ETouchSize, ETouchDpad, EHaptics, ETouchEdit, ETouchReset,
};
struct Item { Entry entry; int action; };

const int kFpsDesktop[] = {-1, kNativeFps, 30, 60, 120, 144, 240, 0};
const int kFpsMobile[] = {-1, kNativeFps, 30};

struct Capture { bool active = false; int page = 0; int action = 0; } g_capture;

// Pages 0-3 keep the entries (and their order) every port's PortMenu has always shown.
std::vector<Item> pageItems(int page) {
    std::vector<Item> v;
    switch (page) {
        case PageDisplay:
            v = {{EWidth, 0}, {EFps, 0}, {ESmooth, 0}, {kMobile ? EOrientation : EFullscreen, 0}, {EWholePixels, 0},
                 {ESoftScaling, 0}, {EFpsCounter, 0}, {EPauseBg, 0}};
            if (g_hd3dOffered) {
                v.insert(v.begin() + 6, {EResolution3d, 0});
                if (g_settings.resolution3d != 1) v.insert(v.begin() + 7, {EAntialias, 0});
            }
            break;
        case PageAudio: v = {{EVolume, 0}, {EMute, 0}}; break;
        case PageKeyboard:
            for (int a = 0; a < ActCount; ++a) v.push_back({EKey, a});
            v.push_back({EResetKeys, 0});
            break;
        case PageGamepad:
            for (int a = kFirstButtonAction; a < ActCount; ++a) v.push_back({EPad, a});
            v.push_back({EDeadzone, 0});
            v.push_back({EResetPad, 0});
            break;
        case PageControls:
            v = {{ENewest, 0}, {EStick, 0}, {ETapHold, 0}};
            if (GAME_INPUT_BUFFER) v.push_back({EInputBuffer, 0});
            if (GAME_OWN_TOUCH_CONTROLS && !kMobile) v.push_back({EGameTouch, 0});  // mobile: on the TOUCH page
            break;
        case PageTouch:
            if (kMobile) v = {{ETouchMode, 0}, {ETouchOpacity, 0}, {ETouchSize, 0}, {ETouchDpad, 0}, {EHaptics, 0}, {ETouchEdit, 0}, {ETouchReset, 0}};
            if (kMobile && GAME_OWN_TOUCH_CONTROLS) v.insert(v.begin() + 1, {EGameTouch, 0});
            break;
        default: break;
    }
    return v;
}

bool itemAt(int page, int index, Item& out) {
    const std::vector<Item> items = pageItems(page);
    if (index < 0 || index >= static_cast<int>(items.size())) return false;
    out = items[static_cast<std::size_t>(index)];
    return true;
}

int stepChoice(const int* choices, int count, int current, int direction) {
    int i = 0;
    for (int k = 0; k < count; ++k) if (choices[k] == current) i = k;
    return choices[(i + (direction < 0 ? count - 1 : 1)) % count];
}
int stepIn(int value, int direction, int step, int lo, int hi) {
    if (direction == 0) return value + step > hi ? lo : value + step; // activate: step up, wrap
    return std::clamp(value + (direction < 0 ? -step : step), lo, hi);
}
int cycle(int value, int count, int direction) { return (value + (direction < 0 ? count - 1 : 1)) % count; }
} // namespace

int pageCount() { return kMobile ? PageTouch + 1 : PageControls + 1; }
std::string pageName(int page) {
    static const char* const names[] = {"DISPLAY", "AUDIO", "KEYBOARD", "GAMEPAD", "CONTROLS", "TOUCH"};
    return page >= 0 && page < pageCount() ? names[page] : "";
}
bool capturing() { return g_capture.active; }
void cancelCapture() { g_capture.active = false; }

} // namespace j2mehost

namespace j2me {
using namespace j2mehost;

int hostPageCount() { return pageCount(); }
std::string hostPageName(int page) { return pageName(page); }
int hostSettingCount(int page) { return static_cast<int>(pageItems(page).size()); }

std::string hostSettingName(int page, int index) {
    Item it;
    if (!itemAt(page, index, it)) return std::string();
    switch (it.entry) {
        case EWidth: return "WIDTH";
        case EFps: return "FRAME RATE";
        case ESmooth: return "SMOOTH MOTION";
        case EFullscreen: return "FULLSCREEN";
        case EOrientation: return "ORIENTATION";
        case EWholePixels: return "WHOLE PIXELS";
        case ESoftScaling: return "SOFT SCALING";
        case EResolution3d: return "3D RESOLUTION";
        case EAntialias: return "ANTI-ALIASING";
        case EFpsCounter: return "FPS COUNTER";
        case EPauseBg: return "PAUSE IN BACKGROUND";
        case EVolume: return "MUSIC VOLUME";
        case EMute: return "MUTE";
        case EKey: case EPad: return kActionLabels[it.action];
        case EResetKeys: return "RESET KEYS";
        case EDeadzone: return "STICK DEADZONE";
        case EResetPad: return "RESET BUTTONS";
        case ENewest: return "NEWEST DIRECTION";
        case EStick: return "STICK SMOOTHING";
        case ETapHold: return "TAP HOLD";
        case EInputBuffer: return "INPUT BUFFER";
        case ETouchMode: return "TOUCH CONTROLS";
        case EGameTouch: return "GAME'S TOUCH CONTROLS";
        case ETouchOpacity: return "OPACITY";
        case ETouchSize: return "SIZE";
        case ETouchDpad: return "DIRECTION PAD";
        case EHaptics: return "VIBRATION";
        case ETouchEdit: return "EDIT LAYOUT";
        case ETouchReset: return "RESET LAYOUT";
    }
    return std::string();
}

std::string hostSettingValue(int page, int index) {
    Item it;
    if (!itemAt(page, index, it)) return std::string();
    const Settings& s = g_settings;
    if (g_capture.active && g_capture.page == page && (it.entry == EKey || it.entry == EPad) && g_capture.action == it.action)
        return it.entry == EKey ? "PRESS A KEY" : "PRESS A BUTTON";
    switch (it.entry) {
        case EWidth: return s.width == 0 ? "AUTO " + std::to_string(g_logicalWidth) : std::to_string(s.width);
        case EFps: return s.fps < 0 ? "DISPLAY " + std::to_string(platform::displayRefresh()) : s.fps == 0 ? "UNLIMITED"
                        : s.fps == kNativeFps ? "ORIGINAL" : std::to_string(s.fps);
        case ESmooth: return onOff(s.interpolation);
        case EFullscreen: return onOff(s.fullscreen);
        case EOrientation: return s.orientation == OrientLandscape ? "LANDSCAPE" : s.orientation == OrientPortrait ? "PORTRAIT" : "AUTO";
        case EWholePixels: return onOff(s.integerScale);
        case ESoftScaling: return onOff(s.smooth);
        case EResolution3d: return s.resolution3d == 0 ? "NATIVE" : s.resolution3d == 1 ? "ORIGINAL" : std::to_string(s.resolution3d) + "X";
        case EAntialias: return s.antialias <= 1 ? "OFF" : std::to_string(s.antialias) + "X";
        case EFpsCounter: return onOff(s.showFps);
        case EPauseBg: return onOff(s.pauseUnfocused);
        case EVolume: return std::to_string(s.volume);
        case EMute: return onOff(s.mute);
        case EKey: {
            std::string v;
            for (int vk : s.keys[it.action]) { if (!v.empty()) v += " "; v += keyName(vk); }
            return v.empty() ? "-" : v;
        }
        case EPad: {
            std::string v;
            for (const auto& b : kPadNames) if (s.pad[it.action] & b.mask) { if (!v.empty()) v += " "; v += b.name; }
            return v.empty() ? "-" : v;
        }
        case EDeadzone: return std::to_string(s.deadzone);
        case ENewest: return onOff(s.newestDirection);
        case EStick: return onOff(s.stickSmoothing);
        case ETapHold: return s.tapHold == 0 ? "OFF" : std::to_string(s.tapHold) + (s.tapHold == 1 ? " TICK" : " TICKS");
        case EInputBuffer: return onOff(s.inputBuffer);
        case ETouchMode: return s.touchMode == TouchOn ? "ON" : s.touchMode == TouchOff ? "OFF" : "AUTO";
        case EGameTouch: return s.gameTouch == GameTouchShow ? "SHOW" : s.gameTouch == GameTouchHide ? "HIDE" : "AUTO";
        case ETouchOpacity: return std::to_string(s.touchOpacity) + "%";
        case ETouchSize: return std::to_string(s.touchSize) + "%";
        case ETouchDpad: return s.floatingDpad ? "FLOATING" : "FIXED";
        case EHaptics: return onOff(s.haptics);
        case ETouchEdit: case EResetKeys: case EResetPad: case ETouchReset: return std::string();
    }
    return std::string();
}

void hostSettingChange(int page, int index, int direction) {
    Item it;
    if (!itemAt(page, index, it)) return;
    Settings& s = g_settings;
    switch (it.entry) {
        case EWidth: s.width = stepChoice(kWidthChoices, static_cast<int>(std::size(kWidthChoices)), s.width, direction); applyLogicalWidth(); break;
        case EFps:
            if (kMobile) s.fps = stepChoice(kFpsMobile, static_cast<int>(std::size(kFpsMobile)), s.fps, direction);
            else s.fps = stepChoice(kFpsDesktop, static_cast<int>(std::size(kFpsDesktop)), s.fps, direction);
            break;
        case ESmooth: s.interpolation = !s.interpolation; reconfigure(); break;
        case EFullscreen: platform::setFullscreen(!s.fullscreen); break;
        case EOrientation: s.orientation = cycle(s.orientation, 3, direction); platform::applyOrientation(); break;
        case EWholePixels: s.integerScale = !s.integerScale; break;
        case ESoftScaling: s.smooth = !s.smooth; break;
        case EResolution3d: {
            static const int kChoices[] = {1, 2, 3, 4, 0}; // original, 2x, 3x, 4x, native
            s.resolution3d = stepChoice(kChoices, static_cast<int>(std::size(kChoices)), s.resolution3d, direction);
            break;
        }
        case EAntialias: {
            static const int kChoices[] = {0, 2, 4, 8};
            s.antialias = stepChoice(kChoices, static_cast<int>(std::size(kChoices)), s.antialias, direction);
            break;
        }
        case EFpsCounter: s.showFps = !s.showFps; break;
        case EPauseBg: s.pauseUnfocused = !s.pauseUnfocused; break;
        case EVolume: s.volume = std::clamp(s.volume + (direction < 0 ? -10 : 10), 0, 100); platform::applyVolume(); break;
        case EMute: s.mute = !s.mute; platform::applyVolume(); break;
        case EKey: case EPad:
            if (direction == 0) { g_capture.active = true; g_capture.page = page; g_capture.action = it.action; }
            break;
        case EResetKeys:
            if (direction == 0) {
                Settings d;
                defaultBindings(d);
                for (int a = 0; a < ActCount; ++a) s.keys[a] = d.keys[a];
            }
            break;
        case EDeadzone: s.deadzone = std::clamp(s.deadzone + (direction == 0 ? 5 : direction < 0 ? -5 : 5), 10, 90); break;
        case EResetPad:
            if (direction == 0) {
                Settings d;
                defaultBindings(d);
                for (int a = 0; a < ActCount; ++a) s.pad[a] = d.pad[a];
            }
            break;
        case ENewest: s.newestDirection = !s.newestDirection; releaseAll(); break;
        case EStick: s.stickSmoothing = !s.stickSmoothing; break;
        case ETapHold: s.tapHold = cycle(s.tapHold, 4, direction); break;
        case EInputBuffer: s.inputBuffer = !s.inputBuffer; reconfigure(); break;
        case ETouchMode: s.touchMode = cycle(s.touchMode, 3, direction); platform::touchLayoutChanged(); break;
        case EGameTouch: s.gameTouch = cycle(s.gameTouch, 3, direction); break;
        case ETouchOpacity: s.touchOpacity = stepIn(s.touchOpacity, direction, 10, 10, 100); break;
        case ETouchSize: s.touchSize = stepIn(s.touchSize, direction, 10, 50, 200); platform::touchLayoutChanged(); break;
        case ETouchDpad: s.floatingDpad = !s.floatingDpad; break;
        case EHaptics: s.haptics = !s.haptics; break;
        case ETouchEdit: if (direction == 0) platform::touchEditLayout(); break;
        case ETouchReset:
            if (direction == 0) {
                s.touchLayout[0].clear();
                s.touchLayout[1].clear();
                platform::touchLayoutChanged();
            }
            break;
    }
}

bool hostSettingCapturing() { return g_capture.active; }
bool hostGameTouchControls() { return gameTouchControlsShown(); }
void hostSettingsClosed() {
    g_capture.active = false;
    saveSettings();
}
} // namespace j2me

// ---------------------------------------------------------------- input

namespace j2mehost {
namespace {
std::map<int, int> g_codeHolds;       // phone key code -> number of sources holding it
std::map<int, bool> g_codeDown;       // phone key code -> the game was told it is down
std::map<int, long long> g_codePressTick;
std::map<int, long long> g_pendingRelease; // tap hold: code -> tick count at which it may go up
std::vector<int> g_pressOrder;        // codes down to the game, oldest first (the game may keep only the last)
std::map<int, int> g_keySent;         // virtual key -> code sent on press
std::map<int, int> g_sourceSent;      // pad / touch source id -> code sent on press
long long g_ticks = 0;
InputDevice g_lastDevice = InputDevice::None;
unsigned g_padPrev = 0;
bool g_stickOn = false, g_stickH = false, g_stickV = false;

int oppositeCode(int code) {
    switch (code) {
        case gameapi::KeyLeft: return gameapi::KeyRight;
        case gameapi::KeyRight: return gameapi::KeyLeft;
        case gameapi::KeyUp: return gameapi::KeyDown;
        case gameapi::KeyDown: return gameapi::KeyUp;
        default: break;
    }
    // a game that steers with other keys (the digits 2, 4, 6, 8): its own bindings' pairs
    const int ctx = gameapi::inputContext();
    const int l = gameKeyFor(ActLeft, ctx), r = gameKeyFor(ActRight, ctx), u = gameKeyFor(ActUp, ctx), d = gameKeyFor(ActDown, ctx);
    if (code == l) return r;
    if (code == r) return l;
    if (code == u) return d;
    if (code == d) return u;
    return 0;
}

void sendDown(int code, bool down) {
    bool& sent = g_codeDown[code];
    if (sent == down) return;
    sent = down;
    g_pressOrder.erase(std::remove(g_pressOrder.begin(), g_pressOrder.end(), code), g_pressOrder.end());
    if (down) {
        g_pressOrder.push_back(code);
        g_codePressTick[code] = g_ticks;
        gameapi::keyPressed(code);
    } else {
        gameapi::keyReleased(code);
    }
}

void finishRelease(int code) {
    g_pendingRelease.erase(code);
    const bool wasDown = g_codeDown[code];
    sendDown(code, false);
    if (!wasDown) return;
    const int other = oppositeCode(code);
    if (g_settings.newestDirection && other && g_codeHolds[other] > 0 && !g_codeDown[other]) {
        sendDown(other, true);  // the older direction, still held, comes back
        return;
    }
    // A game that tracks one key (keyPressed replaces it) gets back a key that is still held (a
    // direction after a jump or an attack), as the phone would after the next press.
    if (!g_pressOrder.empty()) gameapi::keyPressed(g_pressOrder.back());
}

void pressCode(int code) {
    if (code == 0) return;
    if (g_codeHolds[code]++ != 0) return;
    if (g_pendingRelease.count(code)) {
        // pressed again while a tap hold keeps it down: end that press, then this one starts
        g_pendingRelease.erase(code);
        sendDown(code, false);
    }
    if (g_settings.newestDirection)
        if (int other = oppositeCode(code)) {
            g_pendingRelease.erase(other);
            sendDown(other, false);
        }
    sendDown(code, true);
}

void releaseCode(int code) {
    if (code == 0) return;
    auto it = g_codeHolds.find(code);
    if (it == g_codeHolds.end() || it->second == 0) return;
    if (--it->second != 0) return;
    if (g_settings.tapHold > 0 && g_codeDown[code] && g_ticks - g_codePressTick[code] < g_settings.tapHold) {
        g_pendingRelease[code] = g_codePressTick[code] + g_settings.tapHold;
        return;
    }
    finishRelease(code);
}

int keypadCode(int vk) {
    if (vk >= '0' && vk <= '9') return 48 + (vk - '0');
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return 48 + (vk - VK_NUMPAD0);
    if (vk == VK_MULTIPLY) return gameapi::KeyStar;
    if (vk == VK_DIVIDE) return gameapi::KeyPound;
    return 0;
}

void sourceCode(int id, bool down, int code) {
    auto it = g_sourceSent.find(id);
    if (down && it == g_sourceSent.end()) {
        if (!code) return;
        g_sourceSent[id] = code;
        pressCode(code);
    } else if (!down && it != g_sourceSent.end()) {
        const int sent = it->second;
        g_sourceSent.erase(it);
        releaseCode(sent);
    }
}

constexpr int kPadDirSource = 0;       // 0..3: up, down, left, right
constexpr int kPadButtonSource = 8;    // + action
} // namespace

int codeFor(int action) { return gameKeyFor(static_cast<Action>(action), gameapi::inputContext()); }

bool keyDown(int vk) {
    if (g_capture.active) {
        if (g_capture.page == PageKeyboard && !keyName(vk).empty()) {
            if (vk != VK_ESCAPE || g_capture.action == ActPause) {
                for (int a = 0; a < ActCount; ++a) {
                    auto& keys = g_settings.keys[a];
                    keys.erase(std::remove(keys.begin(), keys.end(), vk), keys.end());
                }
                g_settings.keys[g_capture.action] = {vk};
            }
            g_capture.active = false; // Esc cancels (except when binding Pause itself)
        } else if (g_capture.page == PageGamepad && vk == VK_ESCAPE) {
            g_capture.active = false;
        }
        return true;
    }
    g_lastDevice = InputDevice::Keyboard;
    if (g_keySent.count(vk)) return true;
    int code = 0;
    for (int a = 0; a < ActCount && !code; ++a)
        for (int bound : g_settings.keys[a]) if (bound == vk) { code = codeFor(a); break; }
    if (!code) code = keypadCode(vk);
    if (!code) return false;
    g_keySent[vk] = code;
    pressCode(code);
    return true;
}

void keyUp(int vk) {
    auto it = g_keySent.find(vk);
    if (it == g_keySent.end()) return;
    const int code = it->second;
    g_keySent.erase(it);
    releaseCode(code);
}

void padUpdate(const PadState& st) {
    const unsigned buttons = st.buttons;
    bool left, right, up, down;
    const double dead = g_settings.deadzone / 100.0;
    const double sx = st.lx, sy = st.ly, ax = std::fabs(sx), ay = std::fabs(sy);
    if (g_settings.stickSmoothing) {
        // Radial deadzone with hysteresis; Left/Right own the wider sector (host_core.h).
        const double mag = std::sqrt(sx * sx + sy * sy);
        g_stickOn = mag > (g_stickOn ? dead * 0.6 : dead);
        g_stickH = g_stickOn && ay <= ax * (g_stickH ? 3.08 : 2.414);
        g_stickV = g_stickOn && ay >= ax * (g_stickV ? 0.577 : 0.839);
        left = g_stickH && sx < 0; right = g_stickH && sx > 0;
        up = g_stickV && sy > 0; down = g_stickV && sy < 0;
    } else {
        g_stickOn = g_stickH = g_stickV = false;
        left = sx < -dead; right = sx > dead; up = sy > dead; down = sy < -dead;
    }
    left = left || (buttons & PadLeft); right = right || (buttons & PadRight);
    up = up || (buttons & PadUp); down = down || (buttons & PadDown);
    if ((buttons & ~g_padPrev) || ax > dead || ay > dead) g_lastDevice = InputDevice::Pad;
    if (g_capture.active) {
        if (g_capture.page == PageGamepad) {
            const unsigned fresh = buttons & ~g_padPrev;
            for (const auto& b : kPadNames) {
                if (fresh & b.mask) {
                    for (int a = 0; a < ActCount; ++a) g_settings.pad[a] &= ~b.mask;
                    g_settings.pad[g_capture.action] = b.mask;
                    g_capture.active = false;
                    break;
                }
            }
        }
        g_padPrev = buttons;
        return;
    }
    sourceAction(kPadDirSource + 0, up, ActUp);
    sourceAction(kPadDirSource + 1, down, ActDown);
    sourceAction(kPadDirSource + 2, left, ActLeft);
    sourceAction(kPadDirSource + 3, right, ActRight);
    for (int a = kFirstButtonAction; a < ActCount; ++a) sourceAction(kPadButtonSource + a, (buttons & g_settings.pad[a]) != 0, a);
    g_padPrev = buttons;
}

void padDisconnected() {
    for (int id = 0; id < 64; ++id) sourceCode(id, false, 0);
    g_padPrev = 0;
    g_stickOn = g_stickH = g_stickV = false;
}

void sourceAction(int id, bool down, int action) { sourceCode(id, down, down ? codeFor(action) : 0); }
void sourceRaw(int id, bool down, int midpCode) { sourceCode(id, down, midpCode); }

void releaseAll() {
    for (auto& kv : g_codeDown) if (kv.second) gameapi::keyReleased(kv.first);
    g_codeDown.clear();
    g_codeHolds.clear();
    g_pressOrder.clear();
    g_pendingRelease.clear();
    g_keySent.clear();
    g_sourceSent.clear();
}

void afterTick() {
    ++g_ticks;
    if (g_pendingRelease.empty()) return;
    std::vector<int> due;
    for (const auto& kv : g_pendingRelease) if (kv.second <= g_ticks) due.push_back(kv.first);
    for (int code : due) if (g_codeHolds[code] == 0) finishRelease(code); else g_pendingRelease.erase(code);
}

InputDevice lastInputDevice() { return g_lastDevice; }
void noteInputDevice(InputDevice d) { g_lastDevice = d; }

const char* touchLabel(int action) {
    switch (action) {
        case ActUp: return "UP";
        case ActDown: return "DOWN";
        case ActLeft: return "LEFT";
        case ActRight: return "RIGHT";
        default: return kActionLabels[action];
    }
}

} // namespace j2mehost
