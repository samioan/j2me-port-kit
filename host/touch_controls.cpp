// See touch_controls.h.
#include "touch_controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#ifndef GAME_TOUCH_SOFT_LEFT
#define GAME_TOUCH_SOFT_LEFT "SOFT L"   // game_input.h may name the softkeys after what they do
#endif
#ifndef GAME_TOUCH_SOFT_RIGHT
#define GAME_TOUCH_SOFT_RIGHT "SOFT R"
#endif

namespace j2mehost::touch {
namespace {
constexpr int kSourceBase = 1000;      // host_core source ids: kSourceBase + element * 4 + direction
constexpr int kKeypadBase = 1000;      // element index offset of the keypad keys
constexpr int kEditBase = 2000;        // and of the edit bar

struct Slot { float x, y, px, py, size; };
// Face buttons, primary first: landscape (x, y) over the screen, portrait (px, py) in the area below the picture.
const Slot kFace[] = {
    {0.90f, 0.78f, 0.84f, 0.60f, 0.20f},
    {0.77f, 0.87f, 0.64f, 0.78f, 0.15f},
    {0.93f, 0.53f, 0.87f, 0.30f, 0.15f},
    {0.79f, 0.62f, 0.66f, 0.45f, 0.15f},
    {0.67f, 0.74f, 0.47f, 0.62f, 0.13f},
    {0.67f, 0.50f, 0.47f, 0.32f, 0.13f},
};

std::uint32_t withAlpha(std::uint32_t rgb, float alpha) {
    const int a = std::clamp(static_cast<int>(alpha * 255.0f + 0.5f), 0, 255);
    return static_cast<std::uint32_t>(a) << 24 | (rgb & 0xffffff);
}

Element make(const std::string& id, Kind kind, int action, int code, const std::string& label, float x, float y, float size) {
    Element e;
    e.id = id;
    e.kind = kind;
    e.action = action;
    e.code = code;
    e.label = label;
    e.x = x;
    e.y = y;
    e.size = size;
    return e;
}
} // namespace

Controls::Controls() { buildDefaults(); }

void Controls::buildDefaults() {
    landscapeEls_.clear();
    portraitEls_.clear();
    auto both = [&](const Element& land, float px, float py) {
        landscapeEls_.push_back(land);
        Element p = land;
        p.x = px;
        p.y = py;
        portraitEls_.push_back(p);
    };
    both(make("dpad", Kind::Dpad, -1, 0, "", 0.15f, 0.68f, 0.38f), 0.27f, 0.55f);
#ifdef GAME_TOUCH_BUTTONS
    for (const TouchButtonDef& b : kTouchButtons)
        both(make("a" + std::to_string(b.action), Kind::Button, b.action, 0, b.label, b.x, b.y, 0.15f * b.size), b.px, b.py);
#else
    // Up to four bindable actions, each sending a different phone key in play (ActPause is the
    // softkey below). A game names its own with GAME_TOUCH_BUTTONS (game_input.h).
    std::vector<int> codes;
    std::size_t slot = 0;
    for (int a = kFirstButtonAction; a < ActCount && slot < 4; ++a) {
        if (a == ActPause) continue;
        const int code = gameKeyFor(static_cast<Action>(a), 1);
        if (code == 0 || code == gameapi::KeySoftRight || std::find(codes.begin(), codes.end(), code) != codes.end()) continue;
        codes.push_back(code);
        const Slot& s = kFace[slot++];
        both(make("a" + std::to_string(a), Kind::Button, a, 0, touchLabel(a), s.x, s.y, s.size), s.px, s.py);
    }
#endif
    both(make("softl", Kind::Softkey, -1, gameapi::KeySoftLeft, GAME_TOUCH_SOFT_LEFT, 0.07f, 0.08f, 0.11f), 0.13f, 0.08f);
    both(make("softr", Kind::Softkey, -1, gameapi::KeySoftRight, GAME_TOUCH_SOFT_RIGHT, 0.93f, 0.08f, 0.11f), 0.87f, 0.08f);
    both(make("keypad", Kind::KeypadToggle, -1, 0, "123", 0.50f, 0.93f, 0.10f), 0.50f, 0.08f);

    keypad_.clear();
    static const char* const kLabels[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"};
    static const int kCodes[12] = {gameapi::Key1, gameapi::Key2, gameapi::Key3, gameapi::Key4, gameapi::Key5, gameapi::Key6,
                                   gameapi::Key7, gameapi::Key8, gameapi::Key9, gameapi::KeyStar, gameapi::Key0, gameapi::KeyPound};
    for (int i = 0; i < 12; ++i) keypad_.push_back(make(std::string("key") + kLabels[i], Kind::KeypadKey, -1, kCodes[i], kLabels[i], 0, 0, 0.1f));

    editBar_.clear();
    editBar_.push_back(make("done", Kind::EditDone, -1, 0, "DONE", 0.40f, 0.5f, 0.10f));
    editBar_.push_back(make("reset", Kind::EditReset, -1, 0, "RESET", 0.60f, 0.5f, 0.10f));

    applySaved(landscapeEls_, g_settings.touchLayout[0]);
    applySaved(portraitEls_, g_settings.touchLayout[1]);
}

// "id:x,y,scale;..." for the elements that moved.
std::string Controls::serialize(const std::vector<Element>& els) const {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(3);
    bool first = true;
    for (const Element& e : els) {
        out << (first ? "" : ";") << e.id << ":" << e.x << "," << e.y << "," << e.scale;
        first = false;
    }
    return out.str();
}

void Controls::applySaved(std::vector<Element>& els, const std::string& text) {
    std::stringstream in(text);
    std::string item;
    while (std::getline(in, item, ';')) {
        const std::size_t colon = item.find(':');
        if (colon == std::string::npos) continue;
        const std::string id = trim(item.substr(0, colon));
        const char* p = item.c_str() + colon + 1;
        char* end = nullptr;
        const float x = std::strtof(p, &end);
        if (end == p || *end != ',') continue;
        p = end + 1;
        const float y = std::strtof(p, &end);
        if (end == p) continue;
        float s = 1;
        if (*end == ',') s = std::strtof(end + 1, nullptr);
        for (Element& e : els) {
            if (e.id != id) continue;
            e.x = std::clamp(x, 0.0f, 1.0f);
            e.y = std::clamp(y, 0.0f, 1.0f);
            e.scale = std::clamp(s, 0.4f, 3.0f);
        }
    }
}

void Controls::reload() {
    cancelAll();
    buildDefaults();
    if (screenW_ > 0) layout(screenW_, screenH_, portrait_, picture_);
}

Rect Controls::pictureArea(int screenW, int screenH, bool portrait, int logicalW, int logicalH) {
    Rect r{0, 0, static_cast<float>(screenW), static_cast<float>(screenH)};
    if (!portrait || logicalW <= 0 || logicalH <= 0) return r;
    // the picture at full width, leaving at least 38% of the screen for the controls
    r.h = std::min(static_cast<float>(screenW) * logicalH / logicalW, screenH * 0.62f);
    return r;
}

void Controls::place(Element& e) const {
    float s = shortSide_ * e.size * e.scale * (g_settings.touchSize / 100.0f);
    if (e.kind == Kind::KeypadKey) s = e.size;  // laid out in pixels by layout()
    e.r = s * 0.5f;
    if (e.kind == Kind::KeypadKey) return;
    if (e.kind == Kind::EditDone || e.kind == Kind::EditReset) {
        e.cx = screenW_ * e.x;
        e.cy = std::max(e.r, shortSide_ * 0.07f);
        return;
    }
    e.cx = area_.x + area_.w * e.x;
    e.cy = area_.y + area_.h * e.y;
}

void Controls::layout(int screenW, int screenH, bool portrait, Rect picture) {
    if (portrait != portrait_) cancelAll();
    screenW_ = screenW;
    screenH_ = screenH;
    portrait_ = portrait;
    picture_ = picture;
    shortSide_ = static_cast<float>(std::max(1, std::min(screenW, screenH)));
    area_ = Rect{0, 0, static_cast<float>(screenW), static_cast<float>(screenH)};
    if (portrait) {
        const float top = picture.y + picture.h;
        if (screenH - top > shortSide_ * 0.35f) area_ = Rect{0, top, static_cast<float>(screenW), screenH - top};
    }
    for (Element& e : landscapeEls_) place(e);
    for (Element& e : portraitEls_) place(e);
    for (Element& e : editBar_) place(e);
    // the keypad: a 3 x 4 grid in the controls area (portrait) or the middle of the screen
    Rect grid = portrait_ && area_.y > 0 ? Rect{area_.x + area_.w * 0.2f, area_.y + area_.h * 0.18f, area_.w * 0.6f, area_.h * 0.78f}
                                         : Rect{screenW * 0.32f, screenH * 0.22f, screenW * 0.36f, screenH * 0.64f};
    const float cellW = grid.w / 3, cellH = grid.h / 4;
    for (int i = 0; i < 12; ++i) {
        Element& k = keypad_[static_cast<std::size_t>(i)];
        k.cx = grid.x + cellW * (i % 3 + 0.5f);
        k.cy = grid.y + cellH * (i / 3 + 0.5f);
        k.size = std::min(cellW, cellH) * 0.86f;
        k.r = k.size * 0.5f;
    }
}

bool Controls::visible() const {
    if (editing_) return true;
    switch (g_settings.touchMode) {
        case TouchOn: return true;
        case TouchOff: return false;
        default: {
            const InputDevice d = lastInputDevice();
            return d == InputDevice::Touch || d == InputDevice::None;
        }
    }
}

int Controls::hit(float x, float y, bool keypadOnly) const {
    if (editing_)
        for (std::size_t i = 0; i < editBar_.size(); ++i) {
            const Element& e = editBar_[i];
            if (std::fabs(x - e.cx) < e.r * 1.6f && std::fabs(y - e.cy) < e.r * 0.8f) return kEditBase + static_cast<int>(i);
        }
    if (keypadOpen_ && !editing_) {
        for (std::size_t i = 0; i < keypad_.size(); ++i) {
            const Element& k = keypad_[i];
            if (std::fabs(x - k.cx) <= k.r * 1.16f && std::fabs(y - k.cy) <= k.r * 1.16f) return kKeypadBase + static_cast<int>(i);
        }
    }
    if (keypadOnly) return -1;
    const auto& els = active();
    int best = -1;
    float bestD = 0;
    for (std::size_t i = 0; i < els.size(); ++i) {
        const Element& e = els[i];
        if (keypadOpen_ && !editing_ && (e.kind == Kind::Dpad || e.kind == Kind::Button)) continue;
        const float reach = e.kind == Kind::Dpad ? 1.35f : e.kind == Kind::Softkey || e.kind == Kind::KeypadToggle ? 1.5f : 1.2f;
        const float dx = x - e.cx, dy = y - e.cy;
        float d = std::sqrt(dx * dx + dy * dy) / (e.r * reach);
        if (e.kind == Kind::Softkey || e.kind == Kind::KeypadToggle)  // pills are wider than tall
            d = std::max(std::fabs(dx) / (e.r * 1.6f * reach), std::fabs(dy) / (e.r * 0.8f * reach));
        if (d <= 1.0f && (best < 0 || d < bestD)) { best = static_cast<int>(i); bestD = d; }
    }
    return best;
}

void Controls::press(int index, bool down) {
    int& holds = holds_[index];
    if (down) {
        if (holds++ != 0) return;
    } else {
        if (holds == 0 || --holds != 0) return;
    }
    Element* e = nullptr;
    if (index >= kEditBase) e = &editBar_[static_cast<std::size_t>(index - kEditBase)];
    else if (index >= kKeypadBase) e = &keypad_[static_cast<std::size_t>(index - kKeypadBase)];
    else e = &active()[static_cast<std::size_t>(index)];
    e->pressed = down;
    if (down && onPress && g_settings.haptics) onPress();
    const int source = kSourceBase + index * 4;
    switch (e->kind) {
        case Kind::Button: sourceAction(source, down, e->action); break;
        case Kind::Softkey: case Kind::KeypadKey: sourceRaw(source, down, e->code); break;
        case Kind::KeypadToggle: if (down) keypadOpen_ = !keypadOpen_; break;
        case Kind::EditDone: if (!down) finishEdit(); break;
        case Kind::EditReset:
            if (!down) {
                const bool p = portrait_;
                g_settings.touchLayout[p ? 1 : 0].clear();
                buildDefaults();
                layout(screenW_, screenH_, portrait_, picture_);
            }
            break;
        case Kind::Dpad: break;
    }
}

void Controls::setDirs(int index, int dirs) {
    Element& e = active()[static_cast<std::size_t>(index)];
    // one set of directions for the d-pad, whichever finger holds it
    int now = 0;
    for (const auto& kv : pointers_) if (kv.second.element == index) now |= kv.second.dirs;
    (void)dirs;
    const int base = kSourceBase + index * 4;
    static const int kActions[4] = {ActUp, ActDown, ActLeft, ActRight};
    for (int d = 0; d < 4; ++d) sourceAction(base + d, (now >> d) & 1, kActions[d]);
    const bool wasPressed = e.pressed;
    e.pressed = now != 0;
    if (e.pressed && !wasPressed && onPress && g_settings.haptics) onPress();
}

void Controls::updatePointer(int id, Pointer& p, float x, float y) {
    (void)id;
    p.x = x;
    p.y = y;
    if (p.element >= 0 && p.element < kKeypadBase && active()[static_cast<std::size_t>(p.element)].kind == Kind::Dpad) {
        const Element& e = active()[static_cast<std::size_t>(p.element)];
        const float cx = dpadFloating_ ? dpadX_ : e.cx, cy = dpadFloating_ ? dpadY_ : e.cy;
        const float dx = x - cx, dy = y - cy;
        const float dist = std::sqrt(dx * dx + dy * dy);
        int dirs = 0;
        if (dist > e.r * 0.18f) {
            // eight sectors of 45 degrees: diagonals press two directions
            const float angle = std::atan2(-dy, dx) * 57.29578f; // 0 = right, 90 = up
            const float a = angle < 0 ? angle + 360.0f : angle;
            const int sector = static_cast<int>((a + 22.5f) / 45.0f) % 8;
            static const int kDirs[8] = {8, 8 | 1, 1, 1 | 4, 4, 4 | 2, 2, 2 | 8}; // bits: 1 up, 2 down, 4 left, 8 right
            dirs = kDirs[sector];
        }
        p.dirs = dirs;
        setDirs(p.element, dirs);
        return;
    }
    // a finger slides from button to button (not onto the d-pad or the keypad toggle)
    const int now = hit(x, y);
    if (now == p.element) return;
    const auto slides = [&](int idx) {
        if (idx < 0 || idx >= kEditBase) return false;
        if (idx >= kKeypadBase) return true;
        const Kind k = active()[static_cast<std::size_t>(idx)].kind;
        return k == Kind::Button || k == Kind::Softkey;
    };
    if (p.element >= 0 && !slides(p.element)) return;
    if (now >= 0 && !slides(now)) return;
    if (p.element >= 0) press(p.element, false);
    p.element = now;
    if (now >= 0) press(now, true);
}

bool Controls::claims(float x, float y) const {
    if (editing_) return true;
    if (g_settings.touchMode == TouchOff || !visible()) return false;
    if (keypadOpen_ || hit(x, y) >= 0) return true;
    if (!g_settings.floatingDpad) return false;
    for (const auto& e : active())  // the floating d-pad takes touches in its half of the controls area
        if (e.kind == Kind::Dpad && area_.contains(x, y) && (x < area_.x + area_.w * 0.5f) == (e.cx < area_.x + area_.w * 0.5f)) return true;
    return false;
}

void Controls::pointerDown(int id, float x, float y) {
    const bool wasVisible = visible();
    if (!editing_ && g_settings.touchMode == TouchOff) return;
    noteInputDevice(InputDevice::Touch);
    if (editing_) {
        Pointer p;
        p.element = hit(x, y);
        if (p.element >= kEditBase) { press(p.element, true); pointers_[id] = p; return; }
        if (p.element >= 0) {
            Element& e = active()[static_cast<std::size_t>(p.element)];
            p.grabDX = e.cx - x;
            p.grabDY = e.cy - y;
            // a second finger on the same control resizes it
            for (const auto& kv : pointers_)
                if (kv.second.element == p.element) {
                    pinchElement_ = p.element;
                    pinchStart_ = std::hypot(x - kv.second.x, y - kv.second.y);
                    pinchScale_ = e.scale;
                }
        }
        p.x = x;
        p.y = y;
        pointers_[id] = p;
        return;
    }
    if (!wasVisible) return;  // the first touch only brings the controls back
    Pointer p;
    p.x = x;
    p.y = y;
    p.element = hit(x, y);
    if (p.element < 0 && g_settings.floatingDpad && !keypadOpen_) {
        // the floating d-pad: a touch in the d-pad's half of the controls area centres it there
        const auto& els = active();
        for (std::size_t i = 0; i < els.size(); ++i)
            if (els[i].kind == Kind::Dpad && area_.contains(x, y) && (x < area_.x + area_.w * 0.5f) == (els[i].cx < area_.x + area_.w * 0.5f)) {
                bool taken = false;
                for (const auto& kv : pointers_) taken = taken || kv.second.element == static_cast<int>(i);
                if (taken) break;
                p.element = static_cast<int>(i);
                dpadFloating_ = true;
                dpadX_ = x;
                dpadY_ = y;
            }
    }
    auto& slot = pointers_[id];
    slot = p;
    if (p.element < 0) return;
    if (p.element < kKeypadBase && active()[static_cast<std::size_t>(p.element)].kind == Kind::Dpad) updatePointer(id, slot, x, y);
    else press(p.element, true);
}

void Controls::editMove(int id, float x, float y) {
    Pointer& p = pointers_[id];
    p.x = x;
    p.y = y;
    if (p.element < 0 || p.element >= kKeypadBase) return;
    Element& e = active()[static_cast<std::size_t>(p.element)];
    if (pinchElement_ == p.element) {
        for (const auto& kv : pointers_)
            if (kv.first != id && kv.second.element == p.element && pinchStart_ > 1) {
                const float d = std::hypot(x - kv.second.x, y - kv.second.y);
                e.scale = std::clamp(pinchScale_ * d / pinchStart_, 0.4f, 3.0f);
                place(e);
                return;
            }
    }
    const float cx = std::clamp(x + p.grabDX, area_.x, area_.x + area_.w), cy = std::clamp(y + p.grabDY, area_.y, area_.y + area_.h);
    e.x = area_.w > 0 ? (cx - area_.x) / area_.w : 0.5f;
    e.y = area_.h > 0 ? (cy - area_.y) / area_.h : 0.5f;
    place(e);
}

void Controls::pointerMove(int id, float x, float y) {
    auto it = pointers_.find(id);
    if (it == pointers_.end()) return;
    if (editing_) {
        if (it->second.element < kEditBase) editMove(id, x, y);
        return;
    }
    updatePointer(id, it->second, x, y);
}

void Controls::pointerUp(int id) {
    auto it = pointers_.find(id);
    if (it == pointers_.end()) return;
    Pointer p = it->second;
    pointers_.erase(it);
    if (editing_) {
        if (p.element == pinchElement_) pinchElement_ = -1;
        if (p.element >= kEditBase) press(p.element, false);
        return;
    }
    if (p.element < 0) return;
    if (p.element < kKeypadBase && active()[static_cast<std::size_t>(p.element)].kind == Kind::Dpad) {
        setDirs(p.element, 0);
        bool held = false;
        for (const auto& kv : pointers_) held = held || kv.second.element == p.element;
        if (!held) dpadFloating_ = false;
    } else {
        press(p.element, false);
    }
}

void Controls::cancelAll() {
    std::vector<int> ids;
    for (const auto& kv : pointers_) ids.push_back(kv.first);
    for (int id : ids) pointerUp(id);
    pointers_.clear();
    holds_.clear();
    for (auto* v : {&landscapeEls_, &portraitEls_, &keypad_, &editBar_})
        for (Element& e : *v) e.pressed = false;
    dpadFloating_ = false;
    pinchElement_ = -1;
}

void Controls::startEdit() {
    cancelAll();
    keypadOpen_ = false;
    editing_ = true;
}

void Controls::finishEdit() {
    editing_ = false;
    pointers_.clear();
    holds_.clear();
    pinchElement_ = -1;
    g_settings.touchLayout[0] = serialize(landscapeEls_);
    g_settings.touchLayout[1] = serialize(portraitEls_);
    saveSettings();
}

void Controls::draw(std::vector<Shape>& out) const {
    if (!visible()) return;
    const float op = editing_ ? 0.9f : g_settings.touchOpacity / 100.0f;
    const std::uint32_t kFill = 0x202020, kPressed = 0xffd27a, kLine = 0xffffff, kText = 0xffffff;
    auto circle = [&](float x, float y, float d, bool pressed) {
        out.push_back({Shape::Circle, x, y, d, d, withAlpha(pressed ? kPressed : kFill, op * (pressed ? 0.55f : 0.35f)), {}});
        out.push_back({Shape::Ring, x, y, d, d, withAlpha(kLine, op * 0.8f), {}});
    };
    auto pill = [&](float x, float y, float w, float h, bool pressed) {
        out.push_back({Shape::Pill, x, y, w, h, withAlpha(pressed ? kPressed : kFill, op * (pressed ? 0.55f : 0.35f)), {}});
        out.push_back({Shape::PillRing, x, y, w, h, withAlpha(kLine, op * 0.8f), {}});
    };
    auto text = [&](float x, float y, float px, const std::string& s) {
        if (!s.empty()) out.push_back({Shape::Text, x, y, 0, px, withAlpha(kText, std::min(1.0f, op * 1.2f)), s});
    };
    if (editing_) {
        // dim the picture so the controls stand out, and say what to do
        out.push_back({Shape::Pill, screenW_ * 0.5f, screenH_ * 0.5f, static_cast<float>(screenW_), static_cast<float>(screenH_), 0x99000000u, {}});
        text(screenW_ * 0.5f, editBar_[0].cy + shortSide_ * 0.08f, shortSide_ * 0.035f, "DRAG TO MOVE, TWO FINGERS ON ONE TO RESIZE");
    }
    for (const Element& e : active()) {
        if (keypadOpen_ && !editing_ && (e.kind == Kind::Dpad || e.kind == Kind::Button)) continue;
        switch (e.kind) {
            case Kind::Dpad: {
                const float cx = dpadFloating_ ? dpadX_ : e.cx, cy = dpadFloating_ ? dpadY_ : e.cy;
                circle(cx, cy, e.r * 2, false);
                int dirs = 0;
                for (const auto& kv : pointers_) if (kv.second.element >= 0 && kv.second.element < kKeypadBase && &active()[static_cast<std::size_t>(kv.second.element)] == &e) dirs |= kv.second.dirs;
                const float off = e.r * 0.62f, d = e.r * 0.62f;
                const struct { float dx, dy; int bit; const char* glyph; } arms[4] = {
                    {0, -1, 1, "\xe2\x96\xb2"}, {0, 1, 2, "\xe2\x96\xbc"}, {-1, 0, 4, "\xe2\x97\x80"}, {1, 0, 8, "\xe2\x96\xb6"}};
                for (const auto& arm : arms) {
                    const bool on = (dirs & arm.bit) != 0;
                    out.push_back({Shape::Circle, cx + arm.dx * off, cy + arm.dy * off, d, d,
                                   withAlpha(on ? kPressed : kFill, op * (on ? 0.6f : 0.3f)), {}});
                    text(cx + arm.dx * off, cy + arm.dy * off, d * 0.42f, arm.glyph);
                }
                break;
            }
            case Kind::Button:
                circle(e.cx, e.cy, e.r * 2, e.pressed);
                text(e.cx, e.cy, std::min(e.r * 0.5f, e.r * 2.6f / std::max<std::size_t>(4, e.label.size())), e.label);
                break;
            case Kind::Softkey: case Kind::KeypadToggle:
                pill(e.cx, e.cy, e.r * 3.2f, e.r * 1.6f, e.pressed || (e.kind == Kind::KeypadToggle && keypadOpen_));
                text(e.cx, e.cy, e.r * 0.7f, e.label);
                break;
            default: break;
        }
        if (editing_) out.push_back({Shape::Ring, e.cx, e.cy, e.r * 2.3f, e.r * 2.3f, 0xffffd27au, {}});
    }
    if (keypadOpen_ && !editing_)
        for (const Element& k : keypad_) {
            circle(k.cx, k.cy, k.size, k.pressed);
            text(k.cx, k.cy, k.size * 0.42f, k.label);
        }
    if (editing_)
        for (const Element& b : editBar_) {
            pill(b.cx, b.cy, b.r * 3.2f, b.r * 1.6f, b.pressed);
            text(b.cx, b.cy, b.r * 0.7f, b.label);
        }
}

} // namespace j2mehost::touch
