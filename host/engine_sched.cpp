// See engine_sched.h. From the Two Thrones' and the Forgotten Sands' engine_glue.cpp (the hook and
// the service-thread models).
#include "engine_sched.h"
#include "fiber.h"
#include "hd3d.h"

#include <algorithm>

namespace j2me::sched {
namespace {
Config g_config;
Ref<Image> g_screen;
Ref<Graphics> g_graphics;
Ref<Image> g_interp;
std::vector<std::uint32_t> g_base;   // the screen before the recorded tick painted: its incremental parts
std::vector<std::uint32_t> g_nextBase;
bool g_interpolation = false;
bool g_showInterp = false;
bool g_recording = false;
int g_recordedTicks = 0;             // consecutive recorded frames (no in-betweens across a cut)
Ref<Object> g_runnable;              // the game thread
std::vector<Ref<Object>> g_others;   // Hook mode
void* g_hostFiber = nullptr;
void* g_gameFiber = nullptr;
bool g_threadDone = false;
jlong g_clock = kClockStart;
jlong g_boundary = kClockStart;      // clock at the end of the previous tick
jlong g_lastTickMs = 71;

struct Service {
    Ref<Object> runnable;
    void* fiber = nullptr;
    void* caller = nullptr;
    bool finished = false;
};
std::vector<Service*> g_services;
Service* g_currentService = nullptr;

void serviceThread(void* param) {
    Service* s = static_cast<Service*>(param);
    try {
        g_config.run(s->runnable);
    } catch (JavaThrow& e) {
        hostLog("service thread ended: " + jutf8(e.ex->toString()));
    }
    s->finished = true;
    for (;;) fiber::switchTo(s->caller);
}

// One slice of every service thread, in start order (threads started during a slice wait for the next tick).
void runServices() {
    const std::size_t n = g_services.size();
    for (std::size_t i = 0; i < n; ++i) {
        Service* s = g_services[i];
        if (s->finished) continue;
        Service* outer = g_currentService;
        g_currentService = s;
        s->caller = fiber::current();
        fiber::switchTo(s->fiber);
        g_currentService = outer;
    }
}

// A service thread's sleep/yield ends its slice.
bool serviceBlock() {
    Service* s = g_currentService;
    if (s == nullptr || fiber::current() != s->fiber) return false;
    fiber::switchTo(s->caller);
    return true;
}

// Config::frameMs: the painted frame took the phone at least that long.
void frameFloor() {
    if (g_config.frameMs > 0 && g_clock - g_boundary < g_config.frameMs) {
        g_clock = g_boundary + g_config.frameMs;
        System::virtualTime = g_clock;
    }
}

// A high-level screen (midp.h Screen: a Form asking for a name, an Alert) is drawn by the phone,
// not by the game: draw it over the screen at the tick end while it is current.
void paintScreen() {
    if (!Screen::current() || g_screen == nullptr) return;
    try {
        static_cast<Screen*>(Display::shown.p)->paintScreen(*g_graphics.get(), g_screen->width, g_screen->height);
    } catch (JavaThrow& e) {
        hostLog("uncaught in screen paint: " + jutf8(e.ex->toString()));
    }
    recorderDrop();
    g_recordedTicks = 0;
}

void endTick() {
    runServices();
    paintScreen();
    if (g_config.boundary) g_config.boundary();
    g_lastTickMs = g_clock - g_boundary;
    g_boundary = g_clock;
    fiber::switchTo(g_hostFiber);
    System::virtualTime = g_clock;
}

void paintNow(Canvas* canvas) {
    Canvas::repaintPending = false;
    g_graphics->tx = g_graphics->ty = 0;
    g_graphics->setClip(0, 0, g_screen->width, g_screen->height);
    // Games repaint menus and HUD bands incrementally, so in-between frames start from the screen as
    // it was before this paint.
    g_recording = g_interpolation && g_config.recordPaint && g_config.recordPaint();
    if (g_recording) {
        g_nextBase = g_screen->pixels;
        recorderStart(g_graphics.get());
    }
    // HD 3D (hd3d.h): the paint's 3D flushes into the screen, for a host that draws them at its resolution
    hd3d::beginPaint(g_config.rotated ? nullptr : g_graphics.get());
    try {
        canvas->paint(g_graphics);
    } catch (JavaThrow& e) {
        // On the phone paint runs on the event thread; an exception there does not reach the game thread.
        hostLog("uncaught in paint: " + jutf8(e.ex->toString()));
    }
    hd3d::endPaint(*g_screen.get());
    if (g_recording) {
        recorderFinish();
        g_base.swap(g_nextBase);
        ++g_recordedTicks;
    } else {
        recorderDrop();
        g_recordedTicks = 0;
    }
}

void afterBlock() {
    Canvas* canvas = Canvas::repaintPending ? g_config.canvas() : nullptr;
    if (canvas != nullptr) {
        paintNow(canvas);
        frameFloor();
        endTick();
    } else if (g_clock - g_boundary >= kIdleTickMs) {
        endTick();
    }
}

// Config::inputAtBlock: events waiting for the game thread's next sleep/yield.
std::vector<std::pair<std::string, std::function<void()>>> g_pendingInput;

void runEvent(const std::string& what, const std::function<void()>& call) {
    System::virtualTime = g_clock;
    try {
        call();
    } catch (JavaThrow& e) {
        hostLog("uncaught in " + what + ": " + jutf8(e.ex->toString()));
    }
}

void runInput() {
    if (g_pendingInput.empty()) return;
    auto run = std::move(g_pendingInput);
    g_pendingInput.clear();
    for (auto& e : run) runEvent(e.first, e.second);
}

void onYield() {
    if (serviceBlock()) return;
    runInput();
    g_clock += 1;
    System::virtualTime = g_clock;
    afterBlock();
}

void onSleep(jlong ms) {
    if (serviceBlock()) return;
    runInput();
    g_clock += ms > 1 ? ms : 1;
    System::virtualTime = g_clock;
    afterBlock();
}

// A paint from a service thread only paints; the game thread's ends the tick (OracleThread the same).
bool inService() { return g_currentService != nullptr && fiber::current() == g_currentService->fiber; }

// A paint from outside the game thread (a service thread, or startApp before the game fiber runs:
// Orcs & Elves' GameCanvas flushes in its constructor) reaches the screen without ending the tick.
bool offGameThread() { return inService() || g_gameFiber == nullptr || fiber::current() != g_gameFiber; }

void onService(Canvas* canvas) {
    paintNow(canvas);
    if (offGameThread()) return;
    frameFloor();
    endTick();
}

// GameCanvas.flushGraphics: the off-screen buffer goes to the screen (GameCanvas::paint, not the game's
// override) and the tick ends, as serviceRepaints does.
struct FlushPaint : Canvas {
    GameCanvas* source;
    explicit FlushPaint(GameCanvas* s) : source(s) {}
    void paint(Ref<Graphics> g) override { source->GameCanvas::paint(g); }
};

void onFlush(GameCanvas* canvas) {
    FlushPaint flush(canvas);
    paintNow(&flush);
    if (offGameThread()) return;
    frameFloor();
    endTick();
}

void onStart(const Ref<Object>& runnable) {
    if (g_runnable == nullptr && (!g_config.isGameThread || g_config.isGameThread(runnable))) {
        g_runnable = runnable;
        return;
    }
    if (g_config.threads == Threads::Hook) {
        g_others.push_back(runnable);
        return;
    }
    Service* s = new Service();
    s->runnable = runnable;
    s->fiber = fiber::create(1024 * 1024, serviceThread, s);
    g_services.push_back(s);
}

void gameThread(void*) {
    try {
        if (g_runnable != nullptr) g_config.run(g_runnable);
        // Display.callSerially calls, in order (an exception ends that call only); the oracle the same
        while (!Display::serial.empty()) {
            Ref<Object> next = Display::serial.front();
            Display::serial.pop_front();
            try {
                g_config.run(next);
            } catch (JavaThrow& e) {
                hostLog("uncaught in callSerially: " + jutf8(e.ex->toString()));
            }
        }
    } catch (JavaThrow& e) {
        hostLog("game thread ended: " + jutf8(e.ex->toString()));
    }
    g_threadDone = true;
    for (;;) fiber::switchTo(g_hostFiber);
}
} // namespace

void install(const Config& config) {
    g_config = config;
    g_audioMixed = config.audioMixed;
    g_clock = g_boundary = kClockStart;
    System::virtualTime = g_clock;
    Thread::startHook = onStart;
    Thread::yieldHook = onYield;
    Thread::sleepHook = onSleep;
    Canvas::serviceHook = onService;
    GameCanvas::flushHook = onFlush;
}

void startGameFiber() {
    g_hostFiber = fiber::convertThread();
    g_gameFiber = fiber::create(8 * 1024 * 1024, gameThread, nullptr);
}

bool runTick() {
    if (!g_gameFiber) return false;
    g_showInterp = false;
    System::virtualTime = g_clock;
    if (!g_threadDone) fiber::switchTo(g_gameFiber);
    return !g_threadDone;
}

bool threadDone() { return g_threadDone; }
jlong clock() { return g_clock; }
double tickSeconds() { return (g_lastTickMs > 0 ? g_lastTickMs : 1) / 1000.0; }
const std::vector<Ref<Object>>& others() { return g_others; }

void ensureScreen(int width, int height) {
    if (g_screen != nullptr && g_screen->width == width && g_screen->height == height) return;
    Ref<Image> old = g_screen;
    g_screen = Image::createImage(width, height);
    std::fill(g_screen->pixels.begin(), g_screen->pixels.end(), 0xff000000u);
    g_graphics = g_screen->getGraphics();
    if (old != nullptr) {
        const int dx = (g_screen->width - old->width) / 2;
        for (int y = 0; y < std::min(height, old->height); ++y)
            for (int x = 0; x < old->width; ++x)
                if (x + dx >= 0 && x + dx < g_screen->width)
                    g_screen->pixels[static_cast<std::size_t>(y * g_screen->width + x + dx)] = old->pixels[static_cast<std::size_t>(y * old->width + x)];
    }
}

void setInterpolation(bool on) {
    g_interpolation = on;
    if (!on) recorderDrop();
}

bool renderInterpolated(double alpha) {
    if (!g_interpolation || !recorderHasFrame() || g_screen == nullptr || g_recordedTicks < 2) return false;
    if (g_interp == nullptr || g_interp->width != g_screen->width) g_interp = Image::createImage(g_screen->width, g_screen->height);
    if (g_base.size() == g_interp->pixels.size()) g_interp->pixels = g_base;
    Ref<Graphics> g = g_interp->getGraphics();
    if (!recorderReplay(alpha, *g.get())) return false;
    g_showInterp = true;
    return true;
}

gameapi::Frame frame() {
    gameapi::Frame f;
    const Ref<Image>& image = (g_showInterp && g_interp != nullptr) ? g_interp : g_screen;
    if (image == nullptr) return f;
    if (g_config.rotated) {
        // portrait w x h -> landscape h x w: landscape (x, y) = portrait (w - 1 - y, x)
        static std::vector<std::uint32_t> turned;
        const int w = image->width, h = image->height;
        turned.resize(static_cast<std::size_t>(w) * h);
        const std::uint32_t* src = image->pixels.data();
        for (int y = 0; y < w; ++y) {
            std::uint32_t* row = turned.data() + static_cast<std::size_t>(y) * h;
            const std::uint32_t* col = src + (w - 1 - y);
            for (int x = 0; x < h; ++x) row[x] = col[static_cast<std::size_t>(x) * w];
        }
        f.pixels = turned.data();
        f.width = h;
        f.height = w;
        return f;
    }
    f.pixels = image->pixels.data();
    f.width = image->width;
    f.height = image->height;
    return f;
}

bool screenKey(int key, bool down) {
    if (!Screen::current()) return false;
    Ref<Screen> screen = jcast<Ref<Screen>>(Display::shown);
    deliver(down ? "screenKeyPressed" : "screenKeyReleased", [screen, key, down] { screen->key(key, down); });
    return true;
}

void deliver(const char* what, const std::function<void()>& call) {
    if (g_config.inputAtBlock && g_gameFiber && !g_threadDone) {
        g_pendingInput.emplace_back(what, call);
        return;
    }
    runEvent(what, call);
}

} // namespace j2me::sched

namespace gameapi {
// A high-level screen (a Form asking for a name) is current: the host sends typed characters as key
// codes (Screen::key), Backspace as Clear (-8), Enter as select and Esc as the second command.
bool textEntryActive() { return j2me::Screen::current(); }
} // namespace gameapi
