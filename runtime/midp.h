// The slice of MIDP 2.0 / Nokia UI that the translated J2ME games use, drawn into software ARGB
// surfaces. Shared runtime: the same file serves every game of the series; game-specific classes
// (the MIDlet, stubs for classes that are not translated) live in game_platform.h.
#pragma once
#include "jrt.h"

#include <algorithm>
#include <deque>

namespace j2me {

struct Graphics;
struct Font;

struct Image : Object {
    jint width = 0, height = 0;
    bool mutableImage = false;
    bool hasAlpha = false;
    std::vector<std::uint32_t> pixels;
    static Ref<Image> createImage(const Ref<String>& resource);
    static Ref<Image> createImage(jint width, jint height);
    static Ref<Image> createImage(const Arr<jbyte>& data, jint offset, jint length);
    static Ref<Image> createImage(const Ref<Image>& source);
    static Ref<Image> createImage(const Ref<Image>& source, jint x, jint y, jint w, jint h, jint transform);
    static Ref<Image> createImage(const Ref<InputStream>& stream);
    static Ref<Image> createRGBImage(const Arr<jint>& rgb, jint width, jint height, jboolean processAlpha);
    Ref<Graphics> getGraphics();
    jint getWidth() { return width; }
    jint getHeight() { return height; }
    jboolean isMutable() { return mutableImage; }
    void getRGB(const Arr<jint>& out, jint offset, jint scanLength, jint x, jint y, jint w, jint h);
};

// javax.microedition.lcdui.Font. Glyphs are rasterized by the host (GDI on Windows) at the pixel
// sizes the game's original handset used (fontConfigure), without anti-aliasing, so text looks like
// the phone's bitmap system font and measures the same everywhere in a run.
struct Font : Object {
    static constexpr jint FACE_SYSTEM = 0, FACE_MONOSPACE = 32, FACE_PROPORTIONAL = 64;
    static constexpr jint STYLE_PLAIN = 0, STYLE_BOLD = 1, STYLE_ITALIC = 2, STYLE_UNDERLINED = 4;
    static constexpr jint SIZE_MEDIUM = 0, SIZE_SMALL = 8, SIZE_LARGE = 16;
    jint face = 0, style = 0, size = 0;
    static Ref<Font> getFont(jint face, jint style, jint size);
    static Ref<Font> getDefaultFont() { return getFont(0, 0, 0); }
    jint getFace() { return face; }
    jint getStyle() { return style; }
    jint getSize() { return size; }
    jboolean isBold() { return (style & STYLE_BOLD) != 0; }
    jint getHeight();
    jint getBaselinePosition();
    jint charWidth(jchar c);
    jint charsWidth(const Arr<jchar>& chars, jint offset, jint length);
    jint stringWidth(const Ref<String>& s);
    jint substringWidth(const Ref<String>& s, jint offset, jint length);
};
// Pixel heights for SIZE_SMALL / MEDIUM / LARGE on the original handset; set once by the glue.
void fontConfigure(int smallPx, int mediumPx, int largePx, const char* faceName);
std::string fontMetrics();
// Pixels a software renderer wrote into g's target (x, y absolute), kept by an interpolation recording.
void recordPixels(Graphics& g, jint x, jint y, jint w, jint h);
// Characters past the first 256 whose widths fontMetrics also lists (the checker's --font-chars).
void fontMetricsChars(const std::vector<int>& chars);

struct Graphics : Object {
    static constexpr jint HCENTER = 1, VCENTER = 2, LEFT = 4, RIGHT = 8, TOP = 16, BOTTOM = 32, BASELINE = 64;
    static constexpr jint SOLID = 0, DOTTED = 1;
    Ref<Image> target;
    Ref<Font> font;
    jint clipX = 0, clipY = 0, clipW = 0, clipH = 0;
    jint tx = 0, ty = 0;
    jint strokeStyle = 0;
    std::uint32_t color = 0xff000000u;
    explicit Graphics(const Ref<Image>& image);
    void setColor(jint rgb) { color = 0xff000000u | static_cast<std::uint32_t>(rgb); }
    void setColor(jint r, jint g, jint b) { setColor(((r & 255) << 16) | ((g & 255) << 8) | (b & 255)); }
    void setGrayScale(jint v) { setColor(v, v, v); }
    jint getColor() { return static_cast<jint>(color & 0xffffffu); }
    jint getDisplayColor(jint rgb) { return rgb & 0xffffff; } // a 24-bit display
    jint getRedComponent() { return static_cast<jint>((color >> 16) & 0xff); }
    jint getGreenComponent() { return static_cast<jint>((color >> 8) & 0xff); }
    jint getBlueComponent() { return static_cast<jint>(color & 0xff); }
    void setStrokeStyle(jint s) { strokeStyle = s; }
    jint getStrokeStyle() { return strokeStyle; }
    void setClip(jint x, jint y, jint w, jint h);
    void clipRect(jint x, jint y, jint w, jint h);
    jint getClipX() { return clipX - tx; }
    jint getClipY() { return clipY - ty; }
    jint getClipWidth() { return clipW; }
    jint getClipHeight() { return clipH; }
    void translate(jint x, jint y) { tx += x; ty += y; }
    jint getTranslateX() { return tx; }
    jint getTranslateY() { return ty; }
    void fillRect(jint x, jint y, jint w, jint h);
    void drawRect(jint x, jint y, jint w, jint h);
    void fillRoundRect(jint x, jint y, jint w, jint h, jint aw, jint ah);
    void drawRoundRect(jint x, jint y, jint w, jint h, jint aw, jint ah);
    void drawLine(jint x1, jint y1, jint x2, jint y2);
    void fillArc(jint x, jint y, jint w, jint h, jint start, jint arc);
    void drawArc(jint x, jint y, jint w, jint h, jint start, jint arc);
    void fillTriangle(jint x1, jint y1, jint x2, jint y2, jint x3, jint y3);
    void drawImage(const Ref<Image>& image, jint x, jint y, jint anchor);
    void drawRegion(const Ref<Image>& image, jint sx, jint sy, jint w, jint h, jint transform, jint dx, jint dy, jint anchor);
    void drawRGB(const Arr<jint>& rgb, jint offset, jint scanLength, jint x, jint y, jint w, jint h, jboolean processAlpha);
    void copyArea(jint sx, jint sy, jint w, jint h, jint dx, jint dy, jint anchor);
    void setFont(const Ref<Font>& f) { font = f; }
    Ref<Font> getFont();
    void drawString(const Ref<String>& s, jint x, jint y, jint anchor);
    void drawSubstring(const Ref<String>& s, jint offset, jint length, jint x, jint y, jint anchor);
    void drawChar(jchar c, jint x, jint y, jint anchor);
    void drawChars(const Arr<jchar>& chars, jint offset, jint length, jint x, jint y, jint anchor);
    void plot(jint x, jint y);
    void span(jint x1, jint x2, jint y);
    void drawText(const std::u16string& text, jint x, jint y, jint anchor);
};

// com.nokia.mid.ui
struct DirectGraphics : Object {
    static constexpr jint FLIP_HORIZONTAL = 8192, FLIP_VERTICAL = 16384, ROTATE_90 = 90, ROTATE_180 = 180, ROTATE_270 = 270;
    static constexpr jint TYPE_BYTE_1_GRAY = 1, TYPE_USHORT_4444_ARGB = 4444, TYPE_INT_8888_ARGB = 8888, TYPE_USHORT_565_RGB = 565;
    Ref<Graphics> g;
    explicit DirectGraphics(const Ref<Graphics>& graphics) : g(graphics) {}
    void setARGBColor(jint argb) { g->color = static_cast<std::uint32_t>(argb); }
    jint getAlphaComponent() { return static_cast<jint>(g->color >> 24); }
    jint getNativePixelFormat() { return TYPE_INT_8888_ARGB; }
    void drawImage(const Ref<Image>& image, jint x, jint y, jint anchor, jint manipulation);
    void fillPolygon(const Arr<jint>& xs, jint xOffset, const Arr<jint>& ys, jint yOffset, jint n, jint argb);
    void drawPolygon(const Arr<jint>& xs, jint xOffset, const Arr<jint>& ys, jint yOffset, jint n, jint argb);
    void fillTriangle(jint x1, jint y1, jint x2, jint y2, jint x3, jint y3, jint argb);
    void drawTriangle(jint x1, jint y1, jint x2, jint y2, jint x3, jint y3, jint argb);
    void drawPixels(const Arr<jint>& pixels, jboolean transparency, jint offset, jint scan, jint x, jint y, jint w, jint h, jint manipulation, jint format);
    void drawPixels(const Arr<jshort>& pixels, jboolean transparency, jint offset, jint scan, jint x, jint y, jint w, jint h, jint manipulation, jint format);
    void getPixels(const Arr<jint>& pixels, jint offset, jint scan, jint x, jint y, jint w, jint h, jint format);
    void getPixels(const Arr<jshort>& pixels, jint offset, jint scan, jint x, jint y, jint w, jint h, jint format);
};
// com.nokia.mid.ui.DeviceControl: backlight and vibration requests; the desktop has neither.
struct DeviceControl {
    static void setLights(jint, jint) {}
    static void flashLights(jlong) {}
    static void startVibra(jint, jlong) {}
    static void stopVibra() {}
};
struct DirectUtils {
    static Ref<DirectGraphics> getDirectGraphics(const Ref<Graphics>& g) { return jnew<DirectGraphics>(g); }
    static Ref<Image> createImage(jint w, jint h, jint argb);
    static Ref<Image> createImage(const Arr<jbyte>& data, jint offset, jint length) { return Image::createImage(data, offset, length); }
};
// MIDP transform (javax.microedition.lcdui.game.Sprite TRANS_*) for a Nokia manipulation.
jint nokiaTransform(jint manipulation);

// The handset's canvas size (portrait, original pixels) and the wider logical size of the port.
int hostCanvasWidth();
int hostCanvasHeight();

struct Displayable;
struct Display : Object {
    static Ref<Display> getDisplay(const Ref<Object>&) { return jnew<Display>(); }
    // The last Displayable set current: the glue's canvas, and getCurrent() as on a phone (Orcs &
    // Elves II flushes only while its canvas is current). Before kit 2026-11 getCurrent() was null.
    static inline Ref<Object> shown{};
    void setCurrent(const Ref<Object>& d) { shown = d; }
    Ref<Displayable> getCurrent();
    jboolean vibrate(jint) { return false; }
    jboolean flashBacklight(jint) { return false; }
    // callSerially: the calls run in order on the game thread once its run() returns (engine_sched.cpp),
    // as on a phone's event thread; the oracle's Display does the same.
    static inline std::deque<Ref<Object>> serial;
    void callSerially(const Ref<Object>& r) { if (r != nullptr) serial.push_back(r); }
    jint numColors() { return 65536; }
    jint numAlphaLevels() { return 256; }
    jboolean isColor() { return true; }
};

// javax.microedition.lcdui.Command. A desktop has no command bar: commands are kept, never fired.
struct Command : Object {
    Ref<String> label;
    jint type = 0, priority = 0;
    Command(const Ref<String>& l, jint t, jint p) : label(l), type(t), priority(p) {}
    Ref<String> getLabel() { return label; }
    jint getCommandType() { return type; }
    jint getPriority() { return priority; }
};
// Interfaces are not base classes in the translation; a listener is any object.
using CommandListener = Object;

struct Displayable : Object {
    virtual ~Displayable() = default;
    jint getWidth() { return hostCanvasWidth(); }
    jint getHeight() { return hostCanvasHeight(); }
    // A Canvas is shown unless a Screen (Form, Alert) is current; a Screen while it is current.
    jboolean isShown();
    // Commands and the listener are kept: a Screen fires them from keys (Screen::key). A Canvas's
    // commands are never fired (a desktop has no command bar), as before.
    std::vector<Ref<Object>> commands;
    Ref<Object> listener;
    Ref<String> title;
    void addCommand(const Ref<Object>& c) {
        if (c != nullptr && std::find(commands.begin(), commands.end(), c) == commands.end()) commands.push_back(c);
    }
    void removeCommand(const Ref<Object>& c) {
        commands.erase(std::remove(commands.begin(), commands.end(), c), commands.end());
    }
    void setCommandListener(const Ref<Object>& l) { listener = l; }
    Ref<String> getTitle() { return title; }
    void setTitle(const Ref<String>& t) { title = t; }
    // Calls listener.commandAction(command, displayable): the generated portCommandAction (gen/game_port.h,
    // the emitted classes implementing CommandListener), set by the glue.
    static inline void (*commandHook)(const Ref<Object>& listener, const Ref<Object>& command, const Ref<Object>& displayable) = nullptr;
};

// javax.microedition.lcdui high-level screens, for games that ask for a name (a high score) or show
// an error: Form with TextFields and StringItems, Alert. While one is current (Display::shown) the
// canvas is not shown (isShown false, repaint and serviceRepaints do nothing, as on a phone) and key
// events go to the screen (Screen::key): a printable character code types into the Form's first
// TextField, -8 (Clear) or 8 deletes the last character, -5/-6/10/13 fire the first command and -7
// the second, through the listener's commandAction. kit/oracle/adapter's Screen does the same. The
// host draws the screen (Screen::paintScreen, engine_sched) and sends typed characters as key codes.
struct Screen : Displayable {
    // Whether a Screen is current (the canvas is hidden).
    static bool current();
    void key(jint code, bool down);
    void fire(std::size_t index);
    virtual void typed(jint) {}
    virtual void erase() {}
    virtual void paintScreen(Graphics& g, jint width, jint height) = 0;
};
struct Item : Object {
    Ref<String> label;
    Item() = default;
    explicit Item(const Ref<String>& l) : label(l) {}
    Ref<String> getLabel() { return label; }
    void setLabel(const Ref<String>& l) { label = l; }
};
struct StringItem : Item {
    Ref<String> text;
    StringItem(const Ref<String>& l, const Ref<String>& t) : Item(l), text(t) {}
    Ref<String> getText() { return text; }
    void setText(const Ref<String>& t) { text = t; }
};
struct TextField : Item {
    static constexpr jint ANY = 0, EMAILADDR = 1, NUMERIC = 2, PHONENUMBER = 3, URL = 4, DECIMAL = 5,
                          PASSWORD = 0x10000, UNEDITABLE = 0x20000, SENSITIVE = 0x40000, NON_PREDICTIVE = 0x80000,
                          INITIAL_CAPS_WORD = 0x100000, INITIAL_CAPS_SENTENCE = 0x200000, CONSTRAINT_MASK = 0xFFFF;
    std::u16string text;
    jint maxSize, constraints;
    TextField(const Ref<String>& l, const Ref<String>& t, jint max, jint c);
    Ref<String> getString() { return jstr(text); }
    void setString(const Ref<String>& t);
    jint size() { return static_cast<jint>(text.size()); }
    jint getMaxSize() { return maxSize; }
    jint setMaxSize(jint m);
    jint getConstraints() { return constraints; }
    void setConstraints(jint c) { constraints = c; }
    jint getCaretPosition() { return size(); }
    // a typed character, if the constraints take it and there is room
    void typed(jint code);
};
struct Form : Screen {
    std::vector<Ref<Item>> items;
    explicit Form(const Ref<String>& t) { title = t; }
    jint append(const Ref<Item>& item) { items.push_back(item); return static_cast<jint>(items.size()) - 1; }
    jint append(const Ref<String>& s) { return append(jnew<StringItem>(nullptr, s)); }
    Ref<Item> get(jint i);
    void set(jint i, const Ref<Item>& item) { get(i); items[static_cast<std::size_t>(i)] = item; }
    void insert(jint i, const Ref<Item>& item);
    void delete_(jint i) { get(i); items.erase(items.begin() + i); }
    void deleteAll() { items.clear(); }
    jint size() { return static_cast<jint>(items.size()); }
    TextField* field();
    void typed(jint code) override { if (TextField* f = field()) f->typed(code); }
    void erase() override { if (TextField* f = field(); f != nullptr && !f->text.empty()) f->text.pop_back(); }
    void paintScreen(Graphics& g, jint width, jint height) override;
};
struct AlertType : Object {
    jint kind;
    explicit AlertType(jint k) : kind(k) {}
    jboolean playSound(const Ref<Object>&) { return false; }
    static inline Ref<AlertType> INFO = jnew<AlertType>(1), WARNING = jnew<AlertType>(2), ERROR = jnew<AlertType>(3),
                                 ALARM = jnew<AlertType>(4), CONFIRMATION = jnew<AlertType>(5);
};
struct Alert : Screen {
    static constexpr jint FOREVER = -2;
    Ref<String> text;
    Ref<AlertType> type;
    jint timeout = 2000;
    explicit Alert(const Ref<String>& t) { title = t; }
    Alert(const Ref<String>& t, const Ref<String>& s, const Ref<Object>&, const Ref<AlertType>& k) : text(s), type(k) { title = t; }
    Ref<String> getString() { return text; }
    void setString(const Ref<String>& s) { text = s; }
    jint getTimeout() { return timeout; }
    void setTimeout(jint t) { timeout = t; }
    jint getDefaultTimeout() { return 2000; }
    Ref<AlertType> getType() { return type; }
    void setType(const Ref<AlertType>& k) { type = k; }
    void paintScreen(Graphics& g, jint width, jint height) override;
};

struct Canvas : Displayable {
    static constexpr jint UP = 1, DOWN = 6, LEFT = 2, RIGHT = 5, FIRE = 8, GAME_A = 9, GAME_B = 10, GAME_C = 11, GAME_D = 12;
    static constexpr jint KEY_NUM0 = 48, KEY_NUM1 = 49, KEY_NUM2 = 50, KEY_NUM3 = 51, KEY_NUM4 = 52, KEY_NUM5 = 53,
                          KEY_NUM6 = 54, KEY_NUM7 = 55, KEY_NUM8 = 56, KEY_NUM9 = 57, KEY_STAR = 42, KEY_POUND = 35;
    virtual void paint(Ref<Graphics> g) = 0;
    virtual void keyPressed(jint) {}
    virtual void keyReleased(jint) {}
    virtual void keyRepeated(jint) {}
    virtual void pointerPressed(jint, jint) {}
    virtual void pointerReleased(jint, jint) {}
    virtual void pointerDragged(jint, jint) {}
    virtual void hideNotify() {}
    virtual void showNotify() {}
    virtual void sizeChanged(jint, jint) {}
    // repaint() asks for a paint at the thread's next yield/sleep; serviceRepaints() paints now. Both
    // go through the glue (repaintHook / serviceHook), which runs paint and ends the tick.
    // While a Screen is current the canvas is hidden: repaint and serviceRepaints do nothing.
    void repaint() { if (!Screen::current()) repaintPending = true; }
    void repaint(jint, jint, jint, jint) { if (!Screen::current()) repaintPending = true; }
    void serviceRepaints() { if (serviceHook && !Screen::current()) serviceHook(this); }
    static inline bool repaintPending = false;
    static inline void (*serviceHook)(Canvas* canvas) = nullptr;
    void setFullScreenMode(jboolean) {}
    jboolean hasPointerEvents() { return false; }
    jboolean hasPointerMotionEvents() { return false; }
    jboolean hasRepeatEvents() { return false; }
    jboolean isDoubleBuffered() { return true; }
    jint getGameAction(jint keyCode);
    jint getKeyCode(jint gameAction);
    Ref<String> getKeyName(jint keyCode) { return jstr(keyCode); }
};
struct FullCanvas : Canvas {
    static constexpr jint KEY_SOFTKEY1 = -6, KEY_SOFTKEY2 = -7, KEY_SEND = -10, KEY_END = -11, KEY_SOFTKEY3 = -5,
                          KEY_UP_ARROW = -1, KEY_DOWN_ARROW = -2, KEY_LEFT_ARROW = -3, KEY_RIGHT_ARROW = -4;
};

// javax.microedition.lcdui.game.GameCanvas: an off-screen buffer the game draws into (getGraphics)
// and pushes to the screen (flushGraphics: the buffer is drawn and the tick ends, without calling an
// overridden paint), and polled key states. The glue reports keys with keyEvent before delivering
// them (oracle/adapter's GameCanvas.oracleKey does the same on the oracle side).
struct GameCanvas : Canvas {
    static constexpr jint UP_PRESSED = 1 << UP, DOWN_PRESSED = 1 << DOWN, LEFT_PRESSED = 1 << LEFT,
                          RIGHT_PRESSED = 1 << RIGHT, FIRE_PRESSED = 1 << FIRE, GAME_A_PRESSED = 1 << GAME_A,
                          GAME_B_PRESSED = 1 << GAME_B, GAME_C_PRESSED = 1 << GAME_C, GAME_D_PRESSED = 1 << GAME_D;
    explicit GameCanvas(jboolean suppressKeyEvents) : suppressKeys(suppressKeyEvents) {}
    jboolean suppressKeys;
    jint keysHeld = 0, keysLatched = 0;
    Ref<Image> buffer;
    Ref<Graphics> getGraphics();
    void flushGraphics() { if (flushHook) flushHook(this); }
    void flushGraphics(jint, jint, jint, jint) { flushGraphics(); }
    jint getKeyStates() { jint s = keysHeld | keysLatched; keysLatched = 0; return s; }
    void paint(Ref<Graphics> g) override;
    // The key-state bookkeeping for a key event; false when the event is not delivered (suppressed game keys).
    static bool keyEvent(Canvas* canvas, jint keyCode, bool down);
    static inline void (*flushHook)(GameCanvas* canvas) = nullptr;
};

// javax.microedition.lcdui.game Layer, Sprite and TiledLayer (MIDP 2.0). The state is the oracle
// adapter's (oracle/adapter/javax/microedition/lcdui/game); collidesWith compares bounding boxes only.
struct TiledLayer;
struct Layer : Object {
    jint x = 0, y = 0, width = 0, height = 0;
    bool visible = true;
    Layer(jint w, jint h) : width(w), height(h) {}
    void setPosition(jint nx, jint ny) { x = nx; y = ny; }
    void move(jint dx, jint dy) { x += dx; y += dy; }
    jint getX() { return x; }
    jint getY() { return y; }
    jint getWidth() { return width; }
    jint getHeight() { return height; }
    void setVisible(jboolean v) { visible = v; }
    jboolean isVisible() { return visible; }
    virtual void paint(Ref<Graphics> g) = 0;
};
struct Sprite : Layer {
    static constexpr jint TRANS_NONE = 0, TRANS_ROT90 = 5, TRANS_ROT180 = 3, TRANS_ROT270 = 6, TRANS_MIRROR = 2,
                          TRANS_MIRROR_ROT90 = 7, TRANS_MIRROR_ROT180 = 1, TRANS_MIRROR_ROT270 = 4;
    Ref<Image> image;
    jint frameW = 0, frameH = 0, rawFrames = 0, refX = 0, refY = 0, transform = 0, seqIndex = 0;
    std::vector<jint> sequence;
    explicit Sprite(const Ref<Image>& img);
    Sprite(const Ref<Image>& img, jint fw, jint fh);
    explicit Sprite(const Ref<Sprite>& s);
    void setImage(const Ref<Image>& img, jint fw, jint fh);
    void defineReferencePixel(jint rx, jint ry) { refX = rx; refY = ry; }
    void setRefPixelPosition(jint rx, jint ry);
    jint getRefPixelX();
    jint getRefPixelY();
    void setFrame(jint index);
    jint getFrame() { return seqIndex; }
    jint getRawFrameCount() { return rawFrames; }
    jint getFrameSequenceLength() { return static_cast<jint>(sequence.size()); }
    void nextFrame() { seqIndex = (seqIndex + 1) % getFrameSequenceLength(); }
    void prevFrame() { seqIndex = (seqIndex + getFrameSequenceLength() - 1) % getFrameSequenceLength(); }
    void setFrameSequence(const Arr<jint>& seq);
    void setTransform(jint t);
    void defineCollisionRectangle(jint, jint, jint cw, jint ch);
    jboolean collidesWith(const Ref<Sprite>& s, jboolean pixelLevel);
    jboolean collidesWith(const Ref<TiledLayer>& t, jboolean pixelLevel);
    jboolean collidesWith(const Ref<Image>& img, jint ix, jint iy, jboolean pixelLevel);
    void paint(Ref<Graphics> g) override;
    void transformed(jint px, jint py, jint& ox, jint& oy) const;
};
struct TiledLayer : Layer {
    jint columns, rows, tileW, tileH, staticTiles = 0;
    std::vector<jint> cells, animated;
    Ref<Image> image;
    TiledLayer(jint cols, jint rws, const Ref<Image>& img, jint tw, jint th);
    void setStaticTileSet(const Ref<Image>& img, jint tw, jint th);
    jint createAnimatedTile(jint staticIndex);
    void setAnimatedTile(jint index, jint staticIndex);
    jint getAnimatedTile(jint index);
    void setCell(jint col, jint row, jint index);
    jint getCell(jint col, jint row);
    void fillCells(jint col, jint row, jint numCols, jint numRows, jint index);
    jint getCellWidth() { return tileW; }
    jint getCellHeight() { return tileH; }
    jint getColumns() { return columns; }
    jint getRows() { return rows; }
    void paint(Ref<Graphics> g) override;
    void checkIndex(jint index) const;
};

// Audio. By default every source plays through one host channel: most phones these games were made
// for played one sound at a time, and starting a sound stopped the one playing. With g_audioMixed
// (port.json oracle.audio "mixed", sched::Config::audioMixed) sampled audio (WAV) has a channel of
// its own beside the music (MIDI, tones), as on handsets that mixed them (Sony Ericsson): an effect
// stops the effect before it, never the music. The oracle (kit/oracle/adapter) models the same.
enum AudioKind { AudioMidi = 0, AudioWave = 1, AudioTone = 2 };
enum AudioChannel { ChannelMusic = 0, ChannelEffects = 1, AudioChannels = 2 };
extern bool g_audioMixed;
inline int audioChannel(int kind) { return g_audioMixed && kind == AudioWave ? ChannelEffects : ChannelMusic; }

// com.nokia.mid.sound.Sound
struct Sound : Object {
    static constexpr jint FORMAT_TONE = 1, FORMAT_WAV = 5;
    static constexpr jint SOUND_PLAYING = 0, SOUND_STOPPED = 1, SOUND_UNINITIALIZED = 3;
    std::vector<std::uint8_t> data;
    jint type = FORMAT_TONE;
    jint gain = 255;
    bool started = false;
    int channel = ChannelMusic;
    Sound(const Arr<jbyte>& bytes, jint format) { init(bytes, format); }
    Sound(jint frequency, jlong duration) { init(frequency, duration); }
    void init(const Arr<jbyte>& bytes, jint format);
    void init(jint frequency, jlong duration);
    void play(jint loops);
    void stop();
    void resume() {}
    void release() { stop(); }
    jint getState();
    void setGain(jint g);
    jint getGain() { return gain; }
    static jint getConcurrentSoundCount(jint) { return 1; } // per channel
    static Arr<jint> getSupportedFormats() { return Arr<jint>::of({FORMAT_TONE, FORMAT_WAV}); }
};

// javax.microedition.media
struct Control : Object {};
struct Player;
struct VolumeControl : Control {
    Player* player = nullptr;   // whose sound it sets; null once that is gone
    jint level = 100;
    bool muted = false;
    jint setLevel(jint l);
    jint getLevel() { return level; }
    void setMute(jboolean m);
    jboolean isMuted() { return muted; }
};
struct Player : Object {
    static constexpr jint CLOSED = 0, UNREALIZED = 100, REALIZED = 200, PREFETCHED = 300, STARTED = 400;
    std::vector<std::uint8_t> data;
    int kind = AudioMidi;
    int channel = ChannelMusic;
    jint state = UNREALIZED;
    jint loops = 1;
    jlong seekUs = 0;   // where the next start() begins (setMediaTime); 0 again once it has started
    Ref<VolumeControl> volume = jnew<VolumeControl>();
    Player() { volume->player = this; }
    ~Player() { volume->player = nullptr; }
    int gain() const { return volume->muted ? 0 : volume->level * 255 / 100; }
    void gainChanged();
    void realize() { if (state < REALIZED) state = REALIZED; }
    void prefetch() { if (state < PREFETCHED) state = PREFETCHED; }
    void setLoopCount(jint n) { loops = n; }
    void start();
    void stop();
    void deallocate() { if (state == STARTED) stop(); if (state == PREFETCHED) state = REALIZED; }
    void close();
    jint getState();
    // Some games keep every sound in one MIDI file and seek to the one they want. MIDI only: a WAV
    // always starts at its beginning. getMediaTime is not tracked (the oracle's Player agrees).
    jlong setMediaTime(jlong t);
    jlong getMediaTime() { return 0; }
    jlong getDuration() { return -1; }
    Ref<Control> getControl(const Ref<String>& name);
    void addPlayerListener(const Ref<Object>&) {}
    void removePlayerListener(const Ref<Object>&) {}
};
struct MediaException : Exception {
    MediaException() { kind = "javax.microedition.media.MediaException"; }
    explicit MediaException(const Ref<String>& m) : Exception(m) { kind = "javax.microedition.media.MediaException"; }
};
struct Manager {
    static Ref<Player> createPlayer(const Ref<InputStream>& stream, const Ref<String>& type);
    static void playTone(jint, jint, jint) {}
};

// javax.microedition.rms. A store is a list of records kept by the host as one file.
// The exception types are for catch clauses (J2Cpp's catch takes every JavaThrow; throwJava names
// the kind).
#define J2ME_RMS_EXCEPTION(Name, Base) \
    struct Name : Base { \
        Name() { kind = "javax.microedition.rms." #Name; } \
        explicit Name(const Ref<String>& m) : Base(m) { kind = "javax.microedition.rms." #Name; } \
    };
J2ME_RMS_EXCEPTION(RecordStoreException, Exception)
J2ME_RMS_EXCEPTION(RecordStoreFullException, RecordStoreException)
J2ME_RMS_EXCEPTION(RecordStoreNotFoundException, RecordStoreException)
J2ME_RMS_EXCEPTION(RecordStoreNotOpenException, RecordStoreException)
J2ME_RMS_EXCEPTION(InvalidRecordIDException, RecordStoreException)
#undef J2ME_RMS_EXCEPTION
struct RecordEnumeration;
// javax.microedition.io (the Generic Connection Framework). A desktop port makes no network requests:
// Connector::open always throws IOException("network unavailable"), as the oracle's Connector does.
// The connection types exist for the generated code (interfaces are plain Objects in the translation).
struct Connection : Object {
    virtual void close() {}
};
struct InputConnection : Connection {
    virtual Ref<InputStream> openInputStream() { throwJava("java.io.IOException", "network unavailable"); }
    virtual Ref<DataInputStream> openDataInputStream() { throwJava("java.io.IOException", "network unavailable"); }
};
struct OutputConnection : Connection {
    virtual Ref<OutputStream> openOutputStream() { throwJava("java.io.IOException", "network unavailable"); }
    virtual Ref<DataOutputStream> openDataOutputStream() { throwJava("java.io.IOException", "network unavailable"); }
};
struct StreamConnection : InputConnection {
    virtual Ref<OutputStream> openOutputStream() { throwJava("java.io.IOException", "network unavailable"); }
    virtual Ref<DataOutputStream> openDataOutputStream() { throwJava("java.io.IOException", "network unavailable"); }
};
struct ContentConnection : StreamConnection {
    virtual Ref<String> getType() { return nullptr; }
    virtual Ref<String> getEncoding() { return nullptr; }
    virtual jlong getLength() { return -1; }
};
struct HttpConnection : ContentConnection {
    static inline const char16_t* const GET = u"GET";
    static constexpr jint HTTP_OK = 200, HTTP_MULT_CHOICE = 300, HTTP_NOT_FOUND = 404;
    virtual void setRequestMethod(const Ref<String>&) {}
    virtual void setRequestProperty(const Ref<String>&, const Ref<String>&) {}
    virtual jint getResponseCode() { throwJava("java.io.IOException", "network unavailable"); }
    virtual Ref<String> getHeaderField(const Ref<String>&) { return nullptr; }
};
struct ConnectionNotFoundException : IOException {
    ConnectionNotFoundException() { kind = "javax.microedition.io.ConnectionNotFoundException"; }
    explicit ConnectionNotFoundException(const Ref<String>& m) : IOException(m) { kind = "javax.microedition.io.ConnectionNotFoundException"; }
};
struct Connector {
    static constexpr jint READ = 1, WRITE = 2, READ_WRITE = 3;
    static Ref<Connection> open(const Ref<String>& name) { return open(name, READ_WRITE, false); }
    static Ref<Connection> open(const Ref<String>& name, jint mode) { return open(name, mode, false); }
    static Ref<Connection> open(const Ref<String>& name, jint, jboolean) {
        if (name == nullptr) throwJava("java.lang.IllegalArgumentException", "null URL");
        throwJava("java.io.IOException", "network unavailable");
    }
};

struct RecordStore : Object {
    std::string name;
    std::vector<std::pair<jint, std::vector<std::uint8_t>>> records;
    jint nextId = 1;
    static constexpr jint AUTHMODE_PRIVATE = 0, AUTHMODE_ANY = 1;
    static Ref<RecordStore> openRecordStore(const Ref<String>& name, jboolean create);
    // MIDP 2.0: the authorization mode and writability only matter between MIDlet suites.
    static Ref<RecordStore> openRecordStore(const Ref<String>& name, jboolean create, jint, jboolean) { return openRecordStore(name, create); }
    static void deleteRecordStore(const Ref<String>& name);
    static Arr<Ref<String>> listRecordStores();  // null when there are none, as in MIDP
    jint getNumRecords() { return static_cast<jint>(records.size()); }
    jint getNextRecordID() { return nextId; }
    jint getSize();
    jint getSizeAvailable() { return 1 << 20; }
    jint addRecord(const Arr<jbyte>& data, jint offset, jint length);
    void setRecord(jint id, const Arr<jbyte>& data, jint offset, jint length);
    void deleteRecord(jint id);
    jint getRecord(jint id, const Arr<jbyte>& out, jint offset);
    Arr<jbyte> getRecord(jint id);
    jint getRecordSize(jint id);
    Ref<RecordEnumeration> enumerateRecords(const Ref<Object>& filter, const Ref<Object>& comparator, jboolean keepUpdated);
    void closeRecordStore() {}
    std::vector<std::uint8_t>* find(jint id);
    void persist();
};
struct RecordEnumeration : Object {
    Ref<RecordStore> store;
    std::vector<jint> ids;
    std::size_t pos = 0;
    jint numRecords() { return static_cast<jint>(ids.size()); }
    jboolean hasNextElement() { return pos < ids.size(); }
    jint nextRecordId();
    Arr<jbyte> nextRecord() { return store->getRecord(nextRecordId()); }
    void reset() { pos = 0; }
    void destroy() {}
};

// javax.microedition.midlet.MIDlet: application properties come from the JAR manifest (host).
struct MIDlet : Object {
    Ref<String> getAppProperty(const Ref<String>& key);
    void notifyDestroyed();
    void notifyPaused() {}
    void resumeRequest() {}
    jboolean platformRequest(const Ref<String>&) { return false; }
};

// Layer markers the patched draw code emits for render interpolation (kit/java/port/PortNative.java
// is the compile-time stub). They only label draw calls; they never read or change game state.
struct PortNative {
    static void layerScreen();
    static void layerWorld(jint originX, jint originY);
    static void layerTiles(jint originX, jint originY) { layerTiles(0, originX, originY); }
    static void layerTiles(jint id, jint originX, jint originY);
    static void layerActor(const Ref<Object>& actor, jint screenX, jint screenY);
    // A scroll buffer the world is blitted from with wrap-around (period w x h): in-between frames
    // draw it shifted inside the blits' own clips, with its wrapped copies, instead of moving the clips.
    static void tileBuffer(const Ref<Image>& image, jint w, jint h);
    // In-game options menu (full build): host settings by page and index.
    static jint pageCount();
    static Ref<String> pageName(jint page);
    static jint settingCount(jint page);
    static Ref<String> settingName(jint page, jint index);
    static Ref<String> settingValue(jint page, jint index);
    static void settingChange(jint page, jint index, jint direction);
    static jboolean settingCapturing();
    static void settingsClosed();
    // A touch game's own on-screen buttons: the port's patches draw and hit-test them only while true
    // (GAME'S TOUCH CONTROLS). Always true in the checker and the oracle.
    static jboolean gameTouchControls();
};
void recorderStart(Graphics* target);
void recorderFinish();
void recorderDrop();
bool recorderHasFrame();
bool recorderReplay(double alpha, Graphics& out);

// Host hooks (implemented by the platform layer).
int hostPageCount();
std::string hostPageName(int page);
int hostSettingCount(int page);
std::string hostSettingName(int page, int index);
std::string hostSettingValue(int page, int index);
void hostSettingChange(int page, int index, int direction);
bool hostSettingCapturing();
void hostSettingsClosed();
bool hostGameTouchControls();
#ifndef _WIN32
// Fonts on hosts without GDI: a face's height and ascent in pixels, and one glyph's coverage mask
// (width x height bytes, 1 = ink, rows from the top of the cell) and advance. style: Font STYLE_* bits.
bool hostFontMetrics(const std::string& face, int px, int style, int& height, int& ascent);
bool hostGlyph(const std::string& face, int px, int style, char16_t c, int height, int& advance, int& width,
               std::vector<std::uint8_t>& mask);
#endif
bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out);
bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data);
bool hostDeleteSave(const std::string& name);
std::vector<std::string> hostListSaves();  // the record store names that exist
// channel: ChannelMusic, or ChannelEffects (only with g_audioMixed). Starting a sound on a channel
// stops what that channel was playing; the other channel plays on.
// startUs: where in the data the first play begins (microseconds, MIDI only); repeats play all of it.
// gain: the game's own volume for this sound, 0..255 (amplitude); hostAudioGain changes it while it plays.
void hostAudioStart(const std::vector<std::uint8_t>& data, int kind, int loops, int gain, int channel, std::int64_t startUs);
void hostAudioGain(int gain, int channel);
void hostAudioStop(int channel);
bool hostAudioPlaying(int channel);
void hostQuit();
std::string hostAppProperty(const std::string& key);
bool decodePng(const std::uint8_t* data, std::size_t size, int& width, int& height, std::vector<std::uint32_t>& argb, bool& alpha);

} // namespace j2me

// The game's hand-written classes, if any (a MIDlet kept out of the translation, say): the game's
// engine/game_platform.h, seen by the generated code. Optional.
#if __has_include("game_platform.h")
#include "game_platform.h"
#endif
