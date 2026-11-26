// The platform-independent host without an engine or a window: input smoothing (newest direction,
// tap hold, stick hysteresis and sectors), the touch controls in both orientations, the settings
// pages and settings.ini round trip. Built with J2ME_HOST_MOBILE so the touch page is included.
#include "host_core.h"
#include "touch_controls.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace j2mehost;

// ---------------------------------------------------------------- fakes
namespace {
std::vector<std::string> g_events;
int g_haptics = 0;
double g_now = 0;
}
namespace gameapi {
void configure(const Options&) {}
void keyPressed(int k) { g_events.push_back("+" + std::to_string(k)); }
void keyReleased(int k) { g_events.push_back("-" + std::to_string(k)); }
int inputContext() { return 1; }
}
namespace j2mehost::platform {
double now() { return g_now; }
int displayRefresh() { return 60; }
void gameArea(int& w, int& h) { w = 1920; h = 1080; }
void setFullscreen(bool on) { g_settings.fullscreen = on; }
void applyOrientation() {}
void applyVolume() {}
bool writeSettings(const std::string&) { return true; }
void touchEditLayout() {}
void touchLayoutChanged() {}
}
namespace j2me {
int hostPageCount();
std::string hostPageName(int);
int hostSettingCount(int);
std::string hostSettingName(int, int);
std::string hostSettingValue(int, int);
void hostSettingChange(int, int, int);
}

namespace {
int g_failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL: %s\n", what); ++g_failures; }
}
std::string events() {
    std::string s;
    for (const auto& e : g_events) s += (s.empty() ? "" : " ") + e;
    g_events.clear();
    return s;
}
std::string k(int code) { return std::to_string(code); }
void reset() {
    releaseAll();
    g_events.clear();
    g_settings = Settings();
    defaultBindings(g_settings);
}
}

int main() {
    // the phone keys the game's own bindings send in play (game_input.h; some games read digits only)
    const std::string L = k(gameKeyFor(ActLeft, 1)), R = k(gameKeyFor(ActRight, 1)), F = k(gameKeyFor(ActFire, 1));
    const std::string U = k(gameKeyFor(ActUp, 1));

    // newest direction wins, the older comes back
    reset();
    g_settings.tapHold = 0;
    keyDown(VK_LEFT);
    keyDown(VK_RIGHT);
    check(events() == "+" + L + " -" + L + " +" + R, "right after left releases left");
    keyUp(VK_RIGHT);
    check(events() == "-" + R + " +" + L, "left comes back when right ends");
    keyUp(VK_LEFT);
    check(events() == "-" + L, "left ends");

    // off: both stay down (the game's own order)
    reset();
    g_settings.tapHold = 0;
    g_settings.newestDirection = false;
    keyDown(VK_LEFT);
    keyDown(VK_RIGHT);
    check(events() == "+" + L + " +" + R, "without newest direction both are down");
    releaseAll();
    events();

    // tap hold: a press shorter than a tick lasts until the tick has seen it
    reset();
    g_settings.tapHold = 1;
    keyDown(VK_SPACE);
    keyUp(VK_SPACE);
    check(events() == "+" + F, "tap: no release before the tick");
    afterTick();
    check(events() == "-" + F, "tap: released after one tick");
    keyDown(VK_SPACE);
    afterTick();
    afterTick();
    keyUp(VK_SPACE);
    check(events() == "+" + F + " -" + F, "a long press releases at once");

    // stick: engage at the deadzone (40%), let go below 60% of it; Left/Right own the wider sector
    reset();
    g_settings.tapHold = 0;
    PadState pad;
    pad.lx = 0.45f;
    padUpdate(pad);
    check(events() == "+" + R, "stick past the deadzone presses right");
    pad.lx = 0.30f;
    padUpdate(pad);
    check(events().empty(), "stick inside the deadzone above 60% keeps right");
    pad.lx = 0.20f;
    padUpdate(pad);
    check(events() == "-" + R, "stick below 60% of the deadzone lets go");
    pad.lx = 0.80f;
    pad.ly = 0.50f;  // 32 degrees up: still only right
    padUpdate(pad);
    check(events() == "+" + R, "a stick tilted a little up runs without jumping");
    pad.lx = 0.0f;
    pad.ly = 0.0f;
    padUpdate(pad);
    events();
    // without smoothing the old square deadzone
    g_settings.stickSmoothing = false;
    pad.lx = 0.80f;
    pad.ly = 0.50f;
    padUpdate(pad);
    check(events() == "+" + U + " +" + R, "square deadzone presses up and right");
    padDisconnected();
    events();

    // gamepad buttons follow the bindings
    reset();
    g_settings.tapHold = 0;
    pad = PadState();
    pad.buttons = g_settings.pad[ActFire] & ~(g_settings.pad[ActFire] - 1); // its lowest bound button
    padUpdate(pad);
    check(events() == "+" + F, "pad fire button");
    padDisconnected();
    check(events() == "-" + F, "disconnect releases");

    // touch controls, landscape 1920 x 1080
    reset();
    g_settings.tapHold = 0;
    g_settings.touchMode = TouchOn;
    touch::Controls tc;
    tc.onPress = [] { ++g_haptics; };
    tc.layout(1920, 1080, false, touch::Rect{0, 0, 1920, 1080});
    std::vector<touch::Shape> shapes;
    tc.draw(shapes);
    check(!shapes.empty(), "touch controls draw");
    // the d-pad sits at (0.15, 0.68); a finger right of its centre presses right
    const float dx = 1920 * 0.15f, dy = 1080 * 0.68f, r = 1080 * 0.38f * 0.5f;
    tc.pointerDown(1, dx + r * 0.7f, dy);
    check(events() == "+" + R, "d-pad right");
    tc.pointerMove(1, dx + r * 0.6f, dy - r * 0.6f);
    check(events() == "+" + U, "d-pad slides to up-right");
    tc.pointerUp(1);
    const std::string up = events();
    check(up.find("-" + U) != std::string::npos && up.find("-" + R) != std::string::npos, "d-pad release");
    // the primary button, bottom right
    tc.pointerDown(2, 1920 * 0.90f, 1080 * 0.78f);
    check(events() == "+" + F, "touch fire");
    tc.pointerUp(2);
    check(events() == "-" + F, "touch fire release");
    check(g_haptics >= 2, "haptic ticks");
    // the keypad: open it (its toggle sits left of the pause button), press 5
    tc.pointerDown(3, 1920 * 0.44f, 1080 * 0.93f);
    tc.pointerUp(3);
    tc.pointerDown(4, 1920 * 0.5f, 1080 * (0.22f + 0.64f * 1.5f / 4));
    check(events() == "+" + k(gameapi::Key5), "keypad 5");
    tc.pointerUp(4);
    events();
    tc.pointerDown(3, 1920 * 0.44f, 1080 * 0.93f);  // and close it
    tc.pointerUp(3);
    // the pause button sends the pause action
    tc.pointerDown(9, 1920 * 0.56f, 1080 * 0.93f);
    check(events() == "+" + k(codeFor(ActPause)), "touch pause");
    tc.pointerUp(9);
    events();
    // auto mode hides them after a key press, a touch brings them back
    g_settings.touchMode = TouchAuto;
    keyDown(VK_SPACE);
    keyUp(VK_SPACE);
    events();
    check(!tc.visible(), "auto: hidden after the keyboard");
    tc.pointerDown(5, 10, 10);
    tc.pointerUp(5);
    check(tc.visible(), "auto: shown after a touch");

    // portrait 1080 x 2400: the picture on top, the controls below it
    const touch::Rect pic = touch::Controls::pictureArea(1080, 2400, true, kBaseW, kBaseH);
    check(pic.h > 0 && pic.h <= 2400 * 0.62f + 1, "portrait picture leaves room for the controls");
    tc.layout(1080, 2400, true, pic);
    shapes.clear();
    tc.draw(shapes);
    bool below = false;
    for (const auto& s : shapes) if (s.type == touch::Shape::Box && s.y > pic.y + pic.h) below = true;
    check(below, "portrait controls are below the picture");

    // edit mode moves the d-pad and stores the layout for this orientation only
    g_settings.touchMode = TouchOn;
    tc.startEdit();
    const float areaTop = pic.y + pic.h, areaH = 2400 - areaTop;
    tc.pointerDown(6, 1080 * 0.27f, areaTop + areaH * 0.55f);
    tc.pointerMove(6, 1080 * 0.40f, areaTop + areaH * 0.50f);
    tc.pointerUp(6);
    tc.finishEdit();
    check(g_settings.touchLayout[1].find("dpad:0.4") != std::string::npos, "portrait layout stored");
    check(g_settings.touchLayout[0].find("dpad:0.150") != std::string::npos, "landscape layout unchanged");

    // edit mode: undo puts a moved control back; the corner badge hides one, and a hidden control takes no touches
    auto dpadEntry = [] {  // "x,y,scale[,1]" of the stored portrait d-pad
        const std::string& l = g_settings.touchLayout[1];
        const std::size_t at = l.find("dpad:");
        return at == std::string::npos ? std::string() : l.substr(at + 5, l.find(';', at) - at - 5);
    };
    const float dpy = areaTop + areaH * 0.50f, dpr = 1080 * 0.38f * 0.5f;
    tc.startEdit();
    tc.pointerDown(7, 1080 * 0.40f, dpy);
    tc.pointerMove(7, 1080 * 0.60f, dpy);
    tc.pointerUp(7);
    {
        // UNDO: the first entry of the toolbar centred at the top (the layout's own measures)
        const float th = 1080 * 0.085f, px = th * 0.34f, gap = th * 0.08f;
        const float undoW = 4 * px * 0.7f + th * 0.9f, resetW = 5 * px * 0.7f + th * 0.9f, doneW = 4 * px * 0.7f + th * 0.9f;
        const float left = 540 - (undoW + resetW + doneW + 2 * gap) * 0.5f;
        tc.pointerDown(11, left + undoW * 0.5f, 1080 * 0.035f + th * 0.56f);
        tc.pointerUp(11);
    }
    tc.finishEdit();
    check(dpadEntry().rfind("0.400,", 0) == 0, "undo puts the d-pad back");
    tc.startEdit();
    tc.pointerDown(7, 1080 * 0.40f, dpy);
    tc.pointerMove(7, 1080 * 0.60f, dpy);
    tc.pointerUp(7);
    tc.finishEdit();
    check(dpadEntry().rfind("0.600,", 0) == 0, "portrait d-pad moved");
    // hide the d-pad with its badge (top right of the disc)
    tc.startEdit();
    tc.pointerDown(8, 1080 * 0.60f + dpr * 0.74f, dpy - dpr * 0.74f);
    tc.pointerUp(8);
    tc.finishEdit();
    const std::string hiddenEntry = dpadEntry();
    check(hiddenEntry.size() > 2 && hiddenEntry.compare(hiddenEntry.size() - 2, 2, ",1") == 0, "hidden control stored");
    events();
    tc.pointerDown(10, 1080 * 0.60f - dpr * 0.5f, dpy);
    check(events().empty(), "a hidden control takes no touches");
    tc.pointerUp(10);
    tc.reload();
    tc.layout(1080, 2400, true, pic);
    tc.startEdit();
    tc.pointerDown(8, 1080 * 0.60f + dpr * 0.74f, dpy - dpr * 0.74f);  // show it again
    tc.pointerUp(8);
    tc.finishEdit();
    const std::string shownEntry = dpadEntry();
    check(shownEntry.size() > 2 && shownEntry.compare(shownEntry.size() - 2, 2, ",1") != 0, "hidden control shown again");

    // settings.ini round trip
    Settings saved = g_settings;
    saved.tapHold = 2;
    saved.orientation = OrientPortrait;
    saved.newestDirection = false;
    saved.touchOpacity = 40;
    Settings back;
    defaultBindings(back);
    parseSettings(formatSettings(saved), back);
    check(back.tapHold == 2 && back.orientation == OrientPortrait && !back.newestDirection && back.touchOpacity == 40
          && back.touchLayout[1] == saved.touchLayout[1], "settings round trip");

    // pages: display, audio, keyboard, gamepad, controls, touch
    check(j2me::hostPageCount() == 6 && j2me::hostPageName(4) == "CONTROLS" && j2me::hostPageName(5) == "TOUCH", "pages");
    check(j2me::hostSettingName(0, 3) == "ORIENTATION", "mobile display page has orientation");
    check(j2me::hostSettingName(4, 2) == "TAP HOLD", "controls page");
    const int before = g_settings.tapHold;
    j2me::hostSettingChange(4, 2, 1);
    check(g_settings.tapHold == (before + 1) % 4, "tap hold steps");

    // GAME'S TOUCH CONTROLS: without GAME_OWN_TOUCH_CONTROLS the game's own are always on
    g_settings.gameTouch = GameTouchHide;
    check(gameTouchControlsShown() == !GAME_OWN_TOUCH_CONTROLS, "game touch controls: hide only with the port's hook");
    g_settings.gameTouch = GameTouchAuto;
    check(gameTouchControlsShown(), "game touch controls: auto, touch in use");
    Settings gt;
    gt.gameTouch = GameTouchHide;
    Settings gtBack;
    parseSettings(formatSettings(gt), gtBack);
    check(gtBack.gameTouch == (GAME_OWN_TOUCH_CONTROLS ? GameTouchHide : GameTouchAuto), "game touch controls round trip");

    if (g_failures == 0) std::printf("host input: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
