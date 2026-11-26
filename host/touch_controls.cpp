// See touch_controls.h.
#include "touch_controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#ifndef GAME_TOUCH_SOFT_LEFT
#define GAME_TOUCH_SOFT_LEFT "LEFT"     // game_input.h may name the softkeys after what they do
#endif
#ifndef GAME_TOUCH_SOFT_RIGHT
#define GAME_TOUCH_SOFT_RIGHT "RIGHT"
#endif

namespace j2mehost::touch {
namespace {
constexpr int kSourceBase = 1000;      // host_core source ids: kSourceBase + element * 4 + direction
constexpr int kKeypadBase = 1000;      // element index offset of the keypad keys
constexpr int kEditBase = 2000;        // and of the edit bar
constexpr int kBadgeBase = 3000;       // and of the hide badges (edit mode)
enum { EditUndoI, EditResetI, EditDoneI, EditSmallerI, EditLargerI };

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

// ---------------------------------------------------------------- the look
constexpr std::uint32_t kAmber = 0xF5B84B, kWhite = 0xFFFFFF, kInk = 0x1A1305;

std::uint32_t rgba(std::uint32_t rgb, float alpha) {
    const int a = std::clamp(static_cast<int>(alpha * 255.0f + 0.5f), 0, 255);
    return static_cast<std::uint32_t>(a) << 24 | (rgb & 0xffffff);
}

void box(std::vector<Shape>& out, float x, float y, float w, float h, float radius, std::uint32_t top, std::uint32_t bottom = 0,
         float stroke = 0, float blur = 0) {
    Shape s;
    s.type = Shape::Box;
    s.x = x; s.y = y; s.w = w; s.h = h;
    s.radius = radius;
    s.argb = top;
    s.argb2 = bottom;
    s.stroke = stroke;
    s.blur = blur;
    out.push_back(s);
}
void arc(std::vector<Shape>& out, float x, float y, float r, float from, float to, float inner, std::uint32_t argb, float stroke = 0) {
    Shape s;
    s.type = Shape::Box;
    s.x = x; s.y = y; s.w = s.h = r * 2; s.radius = r;
    s.argb = argb;
    s.stroke = stroke;
    s.sector0 = from; s.sector1 = to; s.inner = inner;
    out.push_back(s);
}
void line(std::vector<Shape>& out, float x1, float y1, float x2, float y2, float thick, std::uint32_t argb) {
    Shape s;
    s.type = Shape::Line;
    s.x = x1; s.y = y1; s.w = x2; s.h = y2;
    s.stroke = thick;
    s.argb = argb;
    out.push_back(s);
}
void text(std::vector<Shape>& out, float x, float y, float px, std::uint32_t argb, const std::string& t) {
    if (t.empty()) return;
    Shape s;
    s.type = Shape::Text;
    s.x = x; s.y = y; s.h = px;
    s.argb = argb;
    s.text = t;
    out.push_back(s);
}
// A label's width in the UI face, roughly (capitals, 8% tracking): to place icons beside it.
float textWidth(const std::string& t, float px) {
    std::size_t n = 0;
    for (unsigned char c : t) if ((c & 0xc0) != 0x80) ++n;  // UTF-8 characters
    return static_cast<float>(n) * px * 0.70f;
}

// The material every control shares: a soft shadow (an amber glow while held), a smoked-glass fill
// lighter at the top, a thin light rim and a brighter arc along the top edge.
void glass(std::vector<Shape>& out, float cx, float cy, float hw, float hh, float radius, bool held, float a) {
    const float m = std::min(hw, hh);
    if (held) box(out, cx, cy, hw * 2 + m * 0.5f, hh * 2 + m * 0.5f, radius + m * 0.25f, rgba(kAmber, 0.30f * a), 0, 0, m * 0.45f);
    else box(out, cx, cy + m * 0.12f, hw * 2 + m * 0.1f, hh * 2 + m * 0.1f, radius, rgba(0, 0.38f * a), 0, 0, m * 0.35f);
    if (held) box(out, cx, cy, hw * 2, hh * 2, radius, rgba(0x8a6a34, 0.80f * a), rgba(0x3a2a10, 0.78f * a));
    else box(out, cx, cy, hw * 2, hh * 2, radius, rgba(0x40434c, 0.62f * a), rgba(0x101218, 0.55f * a));
    const float rim = std::max(1.0f, m * 0.035f);
    if (held) box(out, cx, cy, hw * 2, hh * 2, radius, rgba(kAmber, a), 0, rim * 2.0f);
    else {
        box(out, cx, cy, hw * 2, hh * 2, radius, rgba(kWhite, 0.16f * a), 0, rim);
        if (hw == hh) arc(out, cx, cy, hw, -62, 62, 0, rgba(kWhite, 0.22f * a), rim);
    }
}

// Icons drawn with lines and boxes, sized by s (about the label's pixel height).
void iconMenu(std::vector<Shape>& out, float x, float y, float s, std::uint32_t c) {
    const float w = s * 0.5f, t = std::max(1.2f, s * 0.13f);
    for (int i = -1; i <= 1; ++i) line(out, x - w, y + i * s * 0.3f, x + w, y + i * s * 0.3f, t, c);
}
void iconBack(std::vector<Shape>& out, float x, float y, float s, std::uint32_t c) {
    const float t = std::max(1.2f, s * 0.14f);
    line(out, x + s * 0.2f, y - s * 0.38f, x - s * 0.18f, y, t, c);
    line(out, x - s * 0.18f, y, x + s * 0.2f, y + s * 0.38f, t, c);
}
void iconPause(std::vector<Shape>& out, float x, float y, float s, std::uint32_t c) {
    const float w = s * 0.22f, h = s * 0.82f;
    box(out, x - s * 0.22f, y, w, h, w * 0.4f, c);
    box(out, x + s * 0.22f, y, w, h, w * 0.4f, c);
}
void iconKeypad(std::vector<Shape>& out, float x, float y, float s, std::uint32_t c) {
    const float d = s * 0.34f, r = s * 0.11f;
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j) box(out, x + j * d, y + i * d, r * 2, r * 2, r, c);
}
void iconChevron(std::vector<Shape>& out, float tipX, float tipY, float dx, float dy, float s, float t, std::uint32_t c) {
    // (dx, dy): the direction it points; s: how far the wings reach back and aside
    const float bx = tipX - dx * s, by = tipY - dy * s, px = -dy * s, py = dx * s;
    line(out, bx + px, by + py, tipX, tipY, t, c);
    line(out, bx - px, by - py, tipX, tipY, t, c);
}

// A softkey label's icon: known meanings get one, other labels (and the default LEFT / RIGHT) none.
enum class Icon { None, Menu, Back, Pause };
Icon softkeyIcon(const std::string& label) {
    const std::string u = upper(label);
    if (u == "MENU" || u == "OPTIONS") return Icon::Menu;
    if (u == "BACK" || u == "EXIT" || u == "CANCEL") return Icon::Back;
    if (u == "PAUSE") return Icon::Pause;
    return Icon::None;
}

// A button label that names a phone key ("KEY 0", "*", "#", "5"): its glyph, else empty.
std::string keyGlyph(const std::string& label) {
    std::string l = trim(label);
    if (l.size() == 5 && upper(l).rfind("KEY ", 0) == 0) l = l.substr(4);
    if (l.size() == 1 && ((l[0] >= '0' && l[0] <= '9') || l[0] == '*' || l[0] == '#')) return l;
    return std::string();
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
bool isPill(Kind k) { return k == Kind::Softkey || k == Kind::KeypadToggle; }
} // namespace

Controls::Controls() { buildDefaults(); }

void Controls::makeDefaults(std::vector<Element>& landscape, std::vector<Element>& portrait) {
    landscape.clear();
    portrait.clear();
    auto both = [&](const Element& land, float px, float py) {
        landscape.push_back(land);
        Element p = land;
        p.x = px;
        p.y = py;
        portrait.push_back(p);
    };
    both(make("dpad", Kind::Dpad, -1, 0, "", 0.15f, 0.68f, 0.38f), 0.27f, 0.55f);
#ifdef GAME_TOUCH_BUTTONS
    for (const TouchButtonDef& b : kTouchButtons)
        both(make("a" + std::to_string(b.action), Kind::Button, b.action, 0, b.label, b.x, b.y, 0.15f * b.size), b.px, b.py);
#else
    // Up to four bindable actions, each sending a different phone key in play (ActPause is the
    // pause button below). A game names its own with GAME_TOUCH_BUTTONS (game_input.h).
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
    both(make("keypad", Kind::KeypadToggle, -1, 0, "123", 0.44f, 0.93f, 0.10f), 0.44f, 0.08f);
    both(make("pause", Kind::Pause, ActPause, 0, "", 0.56f, 0.93f, 0.08f), 0.58f, 0.08f);
}

void Controls::buildDefaults() {
    makeDefaults(landscapeEls_, portraitEls_);

    keypad_.clear();
    static const char* const kLabels[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"};
    static const char* const kLetters[12] = {"", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ", "", "+", ""};
    static const int kCodes[12] = {gameapi::Key1, gameapi::Key2, gameapi::Key3, gameapi::Key4, gameapi::Key5, gameapi::Key6,
                                   gameapi::Key7, gameapi::Key8, gameapi::Key9, gameapi::KeyStar, gameapi::Key0, gameapi::KeyPound};
    for (int i = 0; i < 12; ++i) {
        keypad_.push_back(make(std::string("key") + kLabels[i], Kind::KeypadKey, -1, kCodes[i], kLabels[i], 0, 0, 0.1f));
        keypad_.back().sub = kLetters[i];
    }

    editBar_.clear();
    editBar_.push_back(make("undo", Kind::EditUndo, -1, 0, "UNDO", 0, 0, 0));
    editBar_.push_back(make("reset", Kind::EditReset, -1, 0, "RESET", 0, 0, 0));
    editBar_.push_back(make("done", Kind::EditDone, -1, 0, "DONE", 0, 0, 0));
    editBar_.push_back(make("smaller", Kind::EditSmaller, -1, 0, "", 0, 0, 0));
    editBar_.push_back(make("larger", Kind::EditLarger, -1, 0, "", 0, 0, 0));

    applySaved(landscapeEls_, g_settings.touchLayout[0]);
    applySaved(portraitEls_, g_settings.touchLayout[1]);
}

// "id:x,y,scale,hidden;..." for every control.
std::string Controls::serialize(const std::vector<Element>& els) const {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(3);
    bool first = true;
    for (const Element& e : els) {
        out << (first ? "" : ";") << e.id << ":" << e.x << "," << e.y << "," << e.scale;
        if (e.hidden) out << ",1";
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
        bool hidden = false;
        if (*end == ',') {
            p = end + 1;
            s = std::strtof(p, &end);
            if (end == p) s = 1;
            if (*end == ',') hidden = std::atoi(end + 1) != 0;
        }
        for (Element& e : els) {
            if (e.id != id) continue;
            e.x = std::clamp(x, 0.0f, 1.0f);
            e.y = std::clamp(y, 0.0f, 1.0f);
            e.scale = std::clamp(s, 0.4f, 3.0f);
            e.hidden = hidden;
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
    if (e.kind == Kind::KeypadKey || e.kind >= Kind::EditUndo) return;  // laid out by layout() / placeEditBar()
    const float s = shortSide_ * e.size * e.scale * (g_settings.touchSize / 100.0f);
    e.r = s * 0.5f;
    e.hw = e.hh = e.r;
    if (e.kind == Kind::KeypadToggle) {
        e.hh = e.r * 0.8f;
        e.hw = e.r * 1.6f;
    } else if (e.kind == Kind::Softkey) {
        e.hh = e.r * 0.8f;
        const float px = e.hh * 0.62f;
        const Icon icon = softkeyIcon(e.label);
        const float content = textWidth(e.label, px) + (icon != Icon::None ? px * 1.75f : 0);
        e.hw = std::max(e.r * 1.6f, content * 0.5f + e.hh * 0.75f);
    }
    e.cx = area_.x + area_.w * e.x;
    e.cy = area_.y + area_.h * e.y;
}

// The edit toolbar (UNDO, RESET, DONE) across the top, and the −/+ chip under the selected control.
void Controls::placeEditBar() {
    const float th = shortSide_ * 0.085f, px = th * 0.34f, gap = th * 0.08f;
    float total = 0;
    for (int i = EditUndoI; i <= EditDoneI; ++i) {
        Element& b = editBar_[static_cast<std::size_t>(i)];
        b.hh = th * 0.5f;
        b.hw = (textWidth(b.label, px) + th * 0.9f) * 0.5f;
        b.r = b.hh;
        total += b.hw * 2 + (i ? gap : 0);
    }
    float x = screenW_ * 0.5f - total * 0.5f;
    const float y = shortSide_ * 0.035f + th * 0.5f + th * 0.06f;
    for (int i = EditUndoI; i <= EditDoneI; ++i) {
        Element& b = editBar_[static_cast<std::size_t>(i)];
        b.cx = x + b.hw;
        b.cy = y;
        x += b.hw * 2 + gap;
    }
    Element& minus = editBar_[EditSmallerI];
    Element& plus = editBar_[EditLargerI];
    minus.hw = plus.hw = th * 0.5f;
    minus.hh = plus.hh = th * 0.42f;
    minus.r = plus.r = minus.hh;
    const auto& els = active();
    if (selected_ < 0 || selected_ >= static_cast<int>(els.size())) {
        minus.cx = plus.cx = -1e6f;
        return;
    }
    const Element& e = els[static_cast<std::size_t>(selected_)];
    const float chipW = th * 3.6f, chipH = th * 0.84f;
    float cy = e.cy + e.hh + th * 0.25f + chipH * 0.5f;
    if (cy + chipH * 0.5f > screenH_) cy = e.cy - e.hh - th * 0.25f - chipH * 0.5f;
    const float cx = std::clamp(e.cx, chipW * 0.5f, screenW_ - chipW * 0.5f);
    minus.cx = cx - chipW * 0.5f + minus.hw;
    plus.cx = cx + chipW * 0.5f - plus.hw;
    minus.cy = plus.cy = cy;
}

void Controls::layout(int screenW, int screenH, bool portrait, Rect picture) {
    if (portrait != portrait_) {
        cancelAll();
        selected_ = -1;
        undo_.clear();
    }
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
    // the keypad: a 3 x 4 grid of handset keys in the controls area (portrait) or the middle of the screen
    Rect grid = portrait_ && area_.y > 0 ? Rect{area_.x + area_.w * 0.2f, area_.y + area_.h * 0.18f, area_.w * 0.6f, area_.h * 0.78f}
                                         : Rect{screenW * 0.32f, screenH * 0.22f, screenW * 0.36f, screenH * 0.64f};
    const float cellW = grid.w / 3, cellH = grid.h / 4;
    for (int i = 0; i < 12; ++i) {
        Element& k = keypad_[static_cast<std::size_t>(i)];
        k.cx = grid.x + cellW * (i % 3 + 0.5f);
        k.cy = grid.y + cellH * (i / 3 + 0.5f);
        k.hh = std::min(cellH * 0.42f, cellW * 0.3f);
        k.hw = std::min(cellW * 0.44f, k.hh * 1.9f);
        k.r = std::min(k.hw, k.hh);
    }
    placeEditBar();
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

void Controls::badgeCentre(const Element& e, float& bx, float& by) const {
    if (e.hw == e.hh) {
        bx = e.cx + e.r * 0.74f;
        by = e.cy - e.r * 0.74f;
    } else {
        bx = e.cx + e.hw - e.hh * 0.2f;
        by = e.cy - e.hh;
    }
}

int Controls::hitBadge(float x, float y) const {
    const auto& els = active();
    float best = badgeRadius() * 1.6f;  // the nearest badge within reach (controls may overlap)
    int found = -1;
    for (std::size_t i = 0; i < els.size(); ++i) {
        float bx, by;
        badgeCentre(els[i], bx, by);
        const float d = std::hypot(x - bx, y - by);
        if (d <= best) { best = d; found = kBadgeBase + static_cast<int>(i); }
    }
    return found;
}

int Controls::hit(float x, float y) const {
    if (editing_)
        for (std::size_t i = 0; i < editBar_.size(); ++i) {
            const Element& e = editBar_[i];
            if (std::fabs(x - e.cx) <= e.hw && std::fabs(y - e.cy) <= e.hh * 1.3f) return kEditBase + static_cast<int>(i);
        }
    if (keypadOpen_ && !editing_) {
        for (std::size_t i = 0; i < keypad_.size(); ++i) {
            const Element& k = keypad_[i];
            if (std::fabs(x - k.cx) <= k.hw * 1.12f && std::fabs(y - k.cy) <= k.hh * 1.18f) return kKeypadBase + static_cast<int>(i);
        }
    }
    const auto& els = active();
    int best = -1;
    float bestD = 0;
    for (std::size_t i = 0; i < els.size(); ++i) {
        const Element& e = els[i];
        if (e.hidden && !editing_) continue;
        if (keypadOpen_ && !editing_ && (e.kind == Kind::Dpad || e.kind == Kind::Button)) continue;
        const float reach = e.kind == Kind::Dpad ? 1.35f : isPill(e.kind) || e.kind == Kind::Pause ? 1.4f : 1.2f;
        const float dx = x - e.cx, dy = y - e.cy;
        float d = std::sqrt(dx * dx + dy * dy) / (e.r * reach);
        if (isPill(e.kind)) d = std::max(std::fabs(dx) / (e.hw * reach), std::fabs(dy) / (e.hh * reach));
        if (d <= 1.0f && (best < 0 || d < bestD)) { best = static_cast<int>(i); bestD = d; }
    }
    return best;
}

void Controls::pushUndo() {
    undo_.push_back(serialize(active()));
    if (undo_.size() > 64) undo_.erase(undo_.begin());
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
        case Kind::Button: case Kind::Pause: sourceAction(source, down, e->action); break;
        case Kind::Softkey: case Kind::KeypadKey: sourceRaw(source, down, e->code); break;
        case Kind::KeypadToggle: if (down) keypadOpen_ = !keypadOpen_; break;
        case Kind::EditDone: if (!down) finishEdit(); break;
        case Kind::EditUndo:
            if (!down && !undo_.empty()) {
                applySaved(active(), undo_.back());
                undo_.pop_back();
                for (Element& el : active()) place(el);
                placeEditBar();
            }
            break;
        case Kind::EditReset:
            if (!down) {
                pushUndo();
                std::vector<Element> land, port;
                makeDefaults(land, port);
                active() = portrait_ ? port : land;
                for (Element& el : active()) place(el);
                placeEditBar();
            }
            break;
        case Kind::EditSmaller: case Kind::EditLarger:
            if (down && selected_ >= 0 && selected_ < static_cast<int>(active().size())) {
                pushUndo();
                Element& sel = active()[static_cast<std::size_t>(selected_)];
                const float step = e->kind == Kind::EditLarger ? 0.1f : -0.1f;
                sel.scale = std::clamp(std::round((sel.scale + step) * 10.0f) / 10.0f, 0.4f, 3.0f);
                place(sel);
                placeEditBar();
            }
            break;
        case Kind::Dpad: break;
    }
}

int Controls::dpadDirs(int index) const {
    int now = 0;
    for (const auto& kv : pointers_) if (kv.second.element == index) now |= kv.second.dirs;
    return now;
}

void Controls::setDirs(int index) {
    Element& e = active()[static_cast<std::size_t>(index)];
    // one set of directions for the d-pad, whichever finger holds it
    const int now = dpadDirs(index);
    const int base = kSourceBase + index * 4;
    static const int kActions[4] = {ActUp, ActDown, ActLeft, ActRight};
    for (int d = 0; d < 4; ++d) sourceAction(base + d, (now >> d) & 1, kActions[d]);
    const bool wasPressed = e.pressed;
    e.pressed = now != 0;
    if (e.pressed && !wasPressed && onPress && g_settings.haptics) onPress();
}

void Controls::updatePointer(Pointer& p, float x, float y) {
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
        setDirs(p.element);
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
        if (e.kind == Kind::Dpad && !e.hidden && area_.contains(x, y) && (x < area_.x + area_.w * 0.5f) == (e.cx < area_.x + area_.w * 0.5f))
            return true;
    return false;
}

void Controls::pointerDown(int id, float x, float y) {
    const bool wasVisible = visible();
    if (!editing_ && g_settings.touchMode == TouchOff) return;
    noteInputDevice(InputDevice::Touch);
    if (editing_) {
        Pointer p;
        p.x = x;
        p.y = y;
        const int bar = hit(x, y);
        if (bar >= kEditBase) {
            p.element = bar;
            pointers_[id] = p;
            press(bar, true);
            return;
        }
        const int badge = hitBadge(x, y);
        if (badge >= 0) {  // the corner badge hides or shows a control
            pushUndo();
            Element& e = active()[static_cast<std::size_t>(badge - kBadgeBase)];
            e.hidden = !e.hidden;
            if (onPress && g_settings.haptics) onPress();
            pointers_[id] = p;
            return;
        }
        p.element = bar;
        if (p.element >= 0) {
            Element& e = active()[static_cast<std::size_t>(p.element)];
            p.grabDX = e.cx - x;
            p.grabDY = e.cy - y;
            bool pinch = false;
            // a second finger on the same control resizes it
            for (const auto& kv : pointers_)
                if (kv.second.element == p.element) {
                    pinch = true;
                    pinchElement_ = p.element;
                    pinchStart_ = std::hypot(x - kv.second.x, y - kv.second.y);
                    pinchScale_ = e.scale;
                }
            if (!pinch) pushUndo();  // dropped again in pointerUp if nothing changed
            selected_ = p.element;
            placeEditBar();
        }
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
            if (els[i].kind == Kind::Dpad && !els[i].hidden && area_.contains(x, y) &&
                (x < area_.x + area_.w * 0.5f) == (els[i].cx < area_.x + area_.w * 0.5f)) {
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
    if (p.element < kKeypadBase && active()[static_cast<std::size_t>(p.element)].kind == Kind::Dpad) updatePointer(slot, x, y);
    else press(p.element, true);
}

void Controls::editMove(int id, float x, float y) {
    Pointer& p = pointers_[id];
    p.x = x;
    p.y = y;
    if (p.element < 0 || p.element >= kKeypadBase) return;
    auto& els = active();
    Element& e = els[static_cast<std::size_t>(p.element)];
    if (pinchElement_ == p.element) {
        for (const auto& kv : pointers_)
            if (kv.first != id && kv.second.element == p.element && pinchStart_ > 1) {
                const float d = std::hypot(x - kv.second.x, y - kv.second.y);
                e.scale = std::clamp(pinchScale_ * d / pinchStart_, 0.4f, 3.0f);
                place(e);
                placeEditBar();
                return;
            }
    }
    float cx = std::clamp(x + p.grabDX, area_.x, area_.x + area_.w), cy = std::clamp(y + p.grabDY, area_.y, area_.y + area_.h);
    // snap: to another control's centre line when near it (and show the line), else to a fine grid
    guides_.clear();
    const float g = shortSide_ * 0.02f;
    bool sx = false, sy = false;
    for (std::size_t i = 0; i < els.size(); ++i) {
        if (static_cast<int>(i) == p.element) continue;
        if (!sx && std::fabs(cx - els[i].cx) < g * 0.75f) { cx = els[i].cx; sx = true; guides_.push_back({true, cx}); }
        if (!sy && std::fabs(cy - els[i].cy) < g * 0.75f) { cy = els[i].cy; sy = true; guides_.push_back({false, cy}); }
    }
    if (!sx) cx = area_.x + std::round((cx - area_.x) / g) * g;
    if (!sy) cy = area_.y + std::round((cy - area_.y) / g) * g;
    cx = std::clamp(cx, area_.x, area_.x + area_.w);
    cy = std::clamp(cy, area_.y, area_.y + area_.h);
    e.x = area_.w > 0 ? (cx - area_.x) / area_.w : 0.5f;
    e.y = area_.h > 0 ? (cy - area_.y) / area_.h : 0.5f;
    place(e);
    placeEditBar();
}

void Controls::pointerMove(int id, float x, float y) {
    auto it = pointers_.find(id);
    if (it == pointers_.end()) return;
    if (editing_) {
        if (it->second.element < kEditBase) editMove(id, x, y);
        return;
    }
    updatePointer(it->second, x, y);
}

void Controls::pointerUp(int id) {
    auto it = pointers_.find(id);
    if (it == pointers_.end()) return;
    Pointer p = it->second;
    pointers_.erase(it);
    if (editing_) {
        guides_.clear();
        if (p.element == pinchElement_) pinchElement_ = -1;
        if (p.element >= kEditBase) press(p.element, false);
        else if (p.element >= 0 && !undo_.empty() && undo_.back() == serialize(active())) undo_.pop_back();  // a tap moved nothing
        return;
    }
    if (p.element < 0) return;
    if (p.element < kKeypadBase && active()[static_cast<std::size_t>(p.element)].kind == Kind::Dpad) {
        setDirs(p.element);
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
    guides_.clear();
}

void Controls::startEdit() {
    cancelAll();
    keypadOpen_ = false;
    editing_ = true;
    selected_ = -1;
    undo_.clear();
    placeEditBar();
}

void Controls::finishEdit() {
    editing_ = false;
    pointers_.clear();
    holds_.clear();
    pinchElement_ = -1;
    selected_ = -1;
    undo_.clear();
    guides_.clear();
    for (Element& e : editBar_) e.pressed = false;
    g_settings.touchLayout[0] = serialize(landscapeEls_);
    g_settings.touchLayout[1] = serialize(portraitEls_);
    saveSettings();
}

void Controls::draw(std::vector<Shape>& out) const {
    if (!visible()) return;
    const float op = editing_ ? 1.0f : g_settings.touchOpacity / 100.0f;
    const auto& els = active();

    if (portrait_ && area_.y > 0) {
        // portrait: the controls sit on a deck under the picture, like the handset's keypad
        box(out, area_.x + area_.w * 0.5f, area_.y + area_.h * 0.5f, area_.w, area_.h, 0, rgba(0x17191F, 1.0f), rgba(0x0C0D10, 1.0f));
        line(out, area_.x, area_.y + 0.5f, area_.x + area_.w, area_.y + 0.5f, 1.0f, rgba(kWhite, 0.08f));
    }
    if (editing_) {
        // dim the picture, a dot grid to place things on, the snap lines of the drag
        const float sw = static_cast<float>(screenW_), sh = static_cast<float>(screenH_);
        box(out, sw * 0.5f, sh * 0.5f, sw, sh, 0, 0x94060709u);
        Shape dots;
        dots.type = Shape::Dots;
        dots.x = area_.x + area_.w * 0.5f;
        dots.y = area_.y + area_.h * 0.5f;
        dots.w = area_.w;
        dots.h = area_.h;
        dots.stroke = shortSide_ * 0.02f * 3;
        dots.radius = std::max(1.0f, shortSide_ * 0.0026f);
        dots.argb = rgba(kWhite, 0.16f);
        out.push_back(dots);
        for (const Guide& gd : guides_) {
            if (gd.vertical) line(out, gd.pos, area_.y, gd.pos, area_.y + area_.h, std::max(1.0f, shortSide_ * 0.0025f), rgba(kAmber, 0.6f));
            else line(out, area_.x, gd.pos, area_.x + area_.w, gd.pos, std::max(1.0f, shortSide_ * 0.0025f), rgba(kAmber, 0.6f));
        }
    }

    const bool keypadCovers = keypadOpen_ && !editing_;
    for (std::size_t i = 0; i < els.size(); ++i) {
        const Element& e = els[i];
        if (e.hidden && !editing_) continue;
        if (keypadCovers && (e.kind == Kind::Dpad || e.kind == Kind::Button)) continue;
        const float a = editing_ ? (e.hidden ? 0.35f : 1.0f) : (e.pressed ? 1.0f : op);
        const std::uint32_t ink = rgba(kWhite, 0.95f * a), soft = rgba(kWhite, 0.72f * a);
        switch (e.kind) {
            case Kind::Dpad: {
                const float cx = dpadFloating_ ? dpadX_ : e.cx, cy = dpadFloating_ ? dpadY_ : e.cy, r = e.r;
                const int dirs = dpadDirs(static_cast<int>(i));
                glass(out, cx, cy, r, r, r, false, a);
                if (dirs) {  // the held direction's wedge
                    static const int kBits[8] = {1, 1 | 8, 8, 8 | 2, 2, 2 | 4, 4, 4 | 1};
                    float centre = 0;
                    for (int s = 0; s < 8; ++s) if (kBits[s] == dirs) centre = s * 45.0f;
                    arc(out, cx, cy, r, centre - 45, centre + 45, r * 0.5f, rgba(kAmber, 0.36f));
                }
                const float sep = std::max(1.0f, r * 0.02f);
                for (int d = 0; d < 4; ++d) {  // faint diagonal dividers
                    const float ax = (d & 1) ? 0.7071f : -0.7071f, ay = (d & 2) ? 0.7071f : -0.7071f;
                    line(out, cx + ax * r * 0.62f, cy + ay * r * 0.62f, cx + ax * r * 0.9f, cy + ay * r * 0.9f, sep, rgba(kWhite, 0.10f * a));
                }
                const struct { float dx, dy; int bit; } arms[4] = {{0, -1, 1}, {1, 0, 8}, {0, 1, 2}, {-1, 0, 4}};
                const float t = std::max(1.5f, r * 0.045f);
                for (const auto& arm : arms) {
                    const bool on = (dirs & arm.bit) != 0;
                    iconChevron(out, cx + arm.dx * r * 0.73f, cy + arm.dy * r * 0.73f, arm.dx, arm.dy, r * 0.15f, t,
                                on ? rgba(kAmber, 1.0f) : rgba(kWhite, 0.9f * a));
                }
                // the thumb rest: follows the finger a little
                float nx = cx, ny = cy;
                for (const auto& kv : pointers_)
                    if (kv.second.element == static_cast<int>(i) && dirs) {
                        float dx = kv.second.x - cx, dy = kv.second.y - cy;
                        const float len = std::hypot(dx, dy), maxLen = r * 0.3f;
                        if (len > maxLen) { dx *= maxLen / len; dy *= maxLen / len; }
                        nx = cx + dx;
                        ny = cy + dy;
                    }
                const float nr = r * 0.31f;
                box(out, nx, ny + nr * 0.15f, nr * 2.1f, nr * 2.1f, nr * 1.05f, rgba(0, 0.35f * a), 0, 0, nr * 0.4f);
                box(out, nx, ny, nr * 2, nr * 2, nr, rgba(kWhite, (dirs ? 0.55f : 0.34f) * a), rgba(kWhite, (dirs ? 0.18f : 0.10f) * a));
                box(out, nx, ny, nr * 2, nr * 2, nr, rgba(kWhite, (dirs ? 0.35f : 0.25f) * a), 0, std::max(1.0f, nr * 0.05f));
                break;
            }
            case Kind::Button: {
                const float r = e.pressed ? e.r * 0.94f : e.r;
                glass(out, e.cx, e.cy, r, r, r, e.pressed, a);
                const std::string glyph = keyGlyph(e.label);
                if (!glyph.empty()) {
                    text(out, e.cx, e.cy - r * 0.12f, r * (glyph == "*" ? 0.8f : 0.7f), ink, glyph);
                    text(out, e.cx, e.cy + r * 0.44f, r * 0.24f, soft, "KEY");
                } else {
                    const float n = std::max(1.0f, textWidth(e.label, 1.0f));
                    text(out, e.cx, e.cy, std::min(r * 0.36f, r * 1.55f / n), ink, e.label);
                }
                break;
            }
            case Kind::Pause: {
                const float r = e.pressed ? e.r * 0.94f : e.r;
                glass(out, e.cx, e.cy, r, r, r, e.pressed, a);
                iconPause(out, e.cx, e.cy, r * 0.8f, ink);
                break;
            }
            case Kind::Softkey: case Kind::KeypadToggle: {
                const bool held = e.pressed || (e.kind == Kind::KeypadToggle && keypadOpen_);
                const float k = e.pressed ? 0.94f : 1.0f, hw = e.hw * k, hh = e.hh * k;
                glass(out, e.cx, e.cy, hw, hh, hh, held, held ? 1.0f : a);
                const std::uint32_t c = held ? rgba(kWhite, 0.98f) : ink;
                const float px = hh * 0.62f, tw = textWidth(e.label, px);
                const Icon icon = e.kind == Kind::KeypadToggle ? Icon::Menu : softkeyIcon(e.label);  // Menu slot = the keypad dots
                const bool before = icon == Icon::Menu;
                const float iw = icon == Icon::None ? 0 : px * 1.1f, gap = icon == Icon::None ? 0 : px * 0.65f;
                const float left = e.cx - (tw + iw + gap) * 0.5f;
                const float textX = before ? left + iw + gap + tw * 0.5f : left + tw * 0.5f;
                const float iconX = before ? left + iw * 0.5f : left + tw + gap + iw * 0.5f;
                text(out, textX, e.cy, px, c, e.label);
                if (e.kind == Kind::KeypadToggle) iconKeypad(out, iconX, e.cy, px * 1.05f, c);
                else if (icon == Icon::Menu) iconMenu(out, iconX, e.cy, px, c);
                else if (icon == Icon::Back) iconBack(out, iconX, e.cy, px, c);
                else if (icon == Icon::Pause) iconPause(out, iconX, e.cy, px * 0.95f, c);
                break;
            }
            default: break;
        }
        if (editing_) {
            const bool sel = static_cast<int>(i) == selected_;
            const float pad = shortSide_ * 0.016f;
            const float cx = e.kind == Kind::Dpad && dpadFloating_ ? dpadX_ : e.cx, cy = e.kind == Kind::Dpad && dpadFloating_ ? dpadY_ : e.cy;
            box(out, cx, cy, (e.hw + pad) * 2, (e.hh + pad) * 2, e.hh + pad, sel ? rgba(kAmber, 1.0f) : rgba(kWhite, 0.4f), 0,
                sel ? std::max(2.0f, shortSide_ * 0.005f) : std::max(1.0f, shortSide_ * 0.0035f));
        }
    }

    if (keypadCovers)
        for (const Element& k : keypad_) {
            const float s = k.pressed ? 0.94f : 1.0f, hw = k.hw * s, hh = k.hh * s;
            glass(out, k.cx, k.cy, hw, hh, hh * 0.55f, k.pressed, k.pressed ? 1.0f : op);
            const std::uint32_t ink = rgba(kWhite, 0.95f * (k.pressed ? 1.0f : op));
            if (k.sub.empty()) {
                text(out, k.cx, k.cy, hh * (k.label == "*" ? 0.95f : 0.8f), ink, k.label);
            } else {
                text(out, k.cx, k.cy - hh * 0.16f, hh * 0.74f, ink, k.label);
                text(out, k.cx, k.cy + hh * 0.5f, hh * 0.28f, rgba(kWhite, 0.7f * (k.pressed ? 1.0f : op)), k.sub);
            }
        }

    if (!editing_) return;
    // hide badges: "−" hides a control, "+" brings it back
    const float rb = badgeRadius();
    for (const Element& e : els) {
        float bx, by;
        badgeCentre(e, bx, by);
        box(out, bx, by + rb * 0.12f, rb * 2.2f, rb * 2.2f, rb * 1.1f, rgba(0, 0.4f), 0, 0, rb * 0.4f);
        box(out, bx, by, rb * 2, rb * 2, rb, rgba(0xE6E9EF, 0.96f));
        const std::uint32_t c = rgba(0x121418, 1.0f);
        const float t = std::max(1.5f, rb * 0.2f);
        line(out, bx - rb * 0.45f, by, bx + rb * 0.45f, by, t, c);
        if (e.hidden) line(out, bx, by - rb * 0.45f, bx, by + rb * 0.45f, t, c);
    }
    // the toolbar
    const Element& first = editBar_[EditUndoI];
    const Element& last = editBar_[EditDoneI];
    const float th = first.hh * 2, pad = th * 0.09f;
    const float barL = first.cx - first.hw - pad, barR = last.cx + last.hw + pad;
    box(out, (barL + barR) * 0.5f, first.cy + th * 0.1f, barR - barL, th + pad * 2, th * 0.5f + pad, rgba(0, 0.4f), 0, 0, th * 0.3f);
    box(out, (barL + barR) * 0.5f, first.cy, barR - barL, th + pad * 2, th * 0.5f + pad, rgba(0x0E1016, 0.92f));
    box(out, (barL + barR) * 0.5f, first.cy, barR - barL, th + pad * 2, th * 0.5f + pad, rgba(kWhite, 0.12f), 0, std::max(1.0f, th * 0.03f));
    for (int i = EditUndoI; i <= EditDoneI; ++i) {
        const Element& b = editBar_[static_cast<std::size_t>(i)];
        const bool done = i == EditDoneI, off = i == EditUndoI && undo_.empty();
        if (done) box(out, b.cx, b.cy, b.hw * 2, b.hh * 2, b.hh, rgba(kAmber, b.pressed ? 0.8f : 1.0f));
        else if (b.pressed) box(out, b.cx, b.cy, b.hw * 2, b.hh * 2, b.hh, rgba(kWhite, 0.12f));
        text(out, b.cx, b.cy, th * 0.34f, done ? rgba(kInk, 1.0f) : rgba(0xE6E9EF, off ? 0.4f : 1.0f), b.label);
    }
    text(out, screenW_ * 0.5f, first.cy + th * 0.5f + pad + th * 0.55f, th * 0.36f, rgba(0xC9D0DB, 0.95f),
         "Drag to move \xc2\xb7 pinch or \xe2\x88\x92 + to resize \xc2\xb7 the corner button hides a control");
    // the −/+ chip of the selected control
    if (selected_ >= 0 && selected_ < static_cast<int>(els.size())) {
        const Element& minus = editBar_[EditSmallerI];
        const Element& plus = editBar_[EditLargerI];
        const float cx = (minus.cx + plus.cx) * 0.5f, w = plus.cx + plus.hw - (minus.cx - minus.hw), h = minus.hh * 2;
        box(out, cx, minus.cy, w, h, h * 0.5f, rgba(kAmber, 1.0f));
        const std::uint32_t c = rgba(kInk, 1.0f);
        const float t = std::max(1.5f, h * 0.08f), s = h * 0.2f;
        if (minus.pressed) box(out, minus.cx, minus.cy, minus.hw * 2, h, h * 0.5f, rgba(kInk, 0.15f));
        if (plus.pressed) box(out, plus.cx, plus.cy, plus.hw * 2, h, h * 0.5f, rgba(kInk, 0.15f));
        line(out, minus.cx - s, minus.cy, minus.cx + s, minus.cy, t, c);
        line(out, plus.cx - s, plus.cy, plus.cx + s, plus.cy, t, c);
        line(out, plus.cx, plus.cy - s, plus.cx, plus.cy + s, t, c);
        const int pct = static_cast<int>(std::lround(els[static_cast<std::size_t>(selected_)].scale * 100.0f));
        text(out, cx, minus.cy, h * 0.42f, c, std::to_string(pct) + "%");
    }
}

} // namespace j2mehost::touch
