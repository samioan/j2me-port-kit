// On-screen touch controls, platform-independent: the layout for each orientation, multi-touch hit
// testing (a finger may slide from one button to the next), the floating d-pad, the phone keypad,
// the edit mode that moves, resizes and hides controls, and what to draw. The platform host feeds
// pointer events in screen pixels and draws the shapes; presses go to host_core's input layer.
//
// Landscape: the controls lie over the picture, the d-pad bottom left, the buttons bottom right,
// the softkeys in the top corners, the keypad and pause buttons bottom centre. Portrait: the picture
// sits at the top and the controls fill the area below it, like the phone's keypad under its screen
// (positions are relative to that area), so turning the device moves them with it. Each orientation
// keeps its own moved layout (settings.ini [touch] landscape= / portrait=).
//
// The look is the same for every game: smoked-glass discs and pills with a light rim and a soft
// shadow, Inter-like capitals, one amber accent for what is held right now.
#pragma once
#include "host_core.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace j2mehost::touch {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

// What the host draws, in order, blended over the picture.
struct Shape {
    enum Type {
        Box,   // a rounded rectangle centred on (x, y), w x h; a circle or pill when radius >= the short half side
        Line,  // a round-capped segment from (x, y) to (w, h), stroke thick
        Text,  // centred on (x, y), h pixels high, in the UI face (medium weight, 8% tracking)
        Dots,  // a grid of dots over the w x h box centred on (x, y): spacing stroke, dot radius radius
    };
    Type type = Box;
    float x = 0, y = 0, w = 0, h = 0;
    float radius = 0;           // Box: corner radius
    float stroke = 0;           // Box: 0 filled, else a ring this wide (inside the edge); Line: thickness
    float blur = 0;             // a soft edge this wide in pixels (shadows, glows); 0 = antialiased only
    std::uint32_t argb = 0xffffffff;
    std::uint32_t argb2 = 0;    // Box: the colour at the bottom edge (vertical gradient); 0 = argb
    float sector0 = 0, sector1 = 0; // Box: only the wedge between these angles (degrees clockwise from up) when sector1 > sector0
    float inner = 0;            // Box with a sector: only outside this radius
    std::string text;
};

enum class Kind {
    Dpad, Button, Softkey, KeypadToggle, Pause, KeypadKey,
    EditUndo, EditReset, EditDone, EditSmaller, EditLarger
};

struct Element {
    std::string id;           // serialized name: "dpad", "a<action>", "softl", "softr", "keypad", "pause"
    Kind kind = Kind::Button;
    int action = -1;          // Action, for buttons and pause
    int code = 0;             // phone key code, for softkeys and keypad keys
    std::string label;
    std::string sub;          // keypad keys: the letters under the digit
    float x = 0, y = 0;       // centre, 0..1 in its area (the screen in landscape, the controls area in portrait)
    float size = 0.15f;       // diameter as a fraction of the screen's short side
    float scale = 1.0f;       // the user's resize in edit mode
    bool hidden = false;      // the user hid it in edit mode
    bool pressed = false;
    // screen geometry after layout(): centre, radius, half extents (pills and keys are wider than r)
    float cx = 0, cy = 0, r = 0, hw = 0, hh = 0;
};

class Controls {
public:
    Controls();

    // The screen, the picture's rectangle and whether the device is held upright. Portrait places the
    // controls in the area below the picture; call again whenever any of these change.
    void layout(int screenW, int screenH, bool portrait, Rect picture);
    // Where the game picture goes: portrait reserves the lower part of the screen for the controls.
    static Rect pictureArea(int screenW, int screenH, bool portrait, int logicalW, int logicalH);

    void pointerDown(int id, float x, float y);
    void pointerMove(int id, float x, float y);
    void pointerUp(int id);
    void cancelAll();
    // Whether a touch at (x, y) belongs to the controls (else a touch game gets it, GAME_POINTER).
    bool claims(float x, float y) const;

    bool visible() const;      // TOUCH CONTROLS: on, off, or auto (after a touch, until a gamepad or key)
    void draw(std::vector<Shape>& out) const;

    bool editing() const { return editing_; }
    void startEdit();
    void finishEdit();         // stores the moved layout in g_settings.touchLayout
    void reload();             // settings changed (size, layout reset)

    std::function<void()> onPress;     // haptic tick

private:
    struct Pointer {
        int element = -1;      // index into the active elements, the keypad (+1000) or the edit bar (+2000); -1 none
        float x = 0, y = 0, grabDX = 0, grabDY = 0;  // current position; edit mode: offset to the control's centre
        int dirs = 0;          // d-pad: bits up, down, left, right
    };
    struct Guide { bool vertical; float pos; };
    std::vector<Element>& active() { return portrait_ ? portraitEls_ : landscapeEls_; }
    const std::vector<Element>& active() const { return portrait_ ? portraitEls_ : landscapeEls_; }
    void buildDefaults();
    static void makeDefaults(std::vector<Element>& landscape, std::vector<Element>& portrait);
    void place(Element& e) const;
    void placeEditBar();
    int hit(float x, float y) const;
    int hitBadge(float x, float y) const;
    void badgeCentre(const Element& e, float& bx, float& by) const;
    float badgeRadius() const { return shortSide_ * 0.028f; }
    void press(int index, bool down);
    void setDirs(int index);
    void updatePointer(Pointer& p, float x, float y);
    void editMove(int id, float x, float y);
    void pushUndo();
    void applySaved(std::vector<Element>& els, const std::string& text);
    std::string serialize(const std::vector<Element>& els) const;
    int dpadDirs(int index) const;

    std::vector<Element> landscapeEls_, portraitEls_, keypad_, editBar_;
    std::map<int, Pointer> pointers_;
    std::map<int, int> holds_;          // element index -> fingers on it
    bool portrait_ = false;
    bool keypadOpen_ = false;
    bool editing_ = false;
    int screenW_ = 0, screenH_ = 0;
    Rect area_, picture_;
    float shortSide_ = 1;
    float dpadX_ = 0, dpadY_ = 0;       // floating d-pad centre while held
    bool dpadFloating_ = false;
    // edit mode
    int selected_ = -1;                 // the control the −/+ chip resizes
    std::vector<std::string> undo_;     // serialized layouts of the active orientation, newest last
    std::vector<Guide> guides_;         // snap lines while dragging
    int pinchElement_ = -1;
    float pinchStart_ = 0, pinchScale_ = 1;
};

} // namespace j2mehost::touch
