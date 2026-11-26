// Connects the generated engine (game_gen.h) to the host-facing API (engine_api.h). This is the only
// hand-written file that sees the game's own identifiers; the schedule, clock and screen are the
// kit's (kit/host/engine_sched.h), the class list, Runnable dispatch and state fingerprint are
// generated from port.json (gen/game_port.h).
//
// The game runs on its own thread (the canvas's run()), scheduled as a fiber on the game clock;
// other threads it starts get one slice per tick (Threads::Services, port.json oracle.threads).
// TODO: describe the game's loop here once known (what a tick is, which threads exist).
#include "engine_api.h"
#include "engine_sched.h"
#include "game_gen.h"
#include "game_port.h"

namespace j2me {
namespace {
gameapi::Options g_options;
bool g_quit = false;
bool g_started = false;
Ref<PortMidlet> g_midlet;

// The canvas: what startApp set current, kept while a high-level screen (a Form, an Alert) is current
// (EngineOracle keeps the one it found after startApp).
Ref<PortCanvas> g_canvas;
PortCanvas* canvas() {
    if (jinstanceof<PortCanvas>(Display::shown)) g_canvas = jcast<Ref<PortCanvas>>(Display::shown);
    return g_canvas.get();
}
}

int hostCanvasWidth() { return gameapi::kBaseWidth; }
int hostCanvasHeight() { return gameapi::kBaseHeight; }
void hostQuit() { g_quit = true; }

} // namespace j2me

namespace gameapi {
using namespace j2me;

void configure(const Options& options) {
    // TODO (widescreen): pass options.screenWidth to the port patches (tools/port_java/PortConfig).
#if GAME_INPUT_BUFFER
    PortConfig::inputBuffer = options.inputBuffer; // PortConfig.inputTick (game_host.h)
#endif
    sched::setInterpolation(options.interpolation);
    const bool menu = g_started ? g_options.optionsMenu : options.optionsMenu;
    g_options = options;
    g_options.optionsMenu = menu;
}

void start(std::int64_t randomSeed, bool) {
    if (g_started) return;
    g_started = true;
    fontConfigure(12, 14, 16, "Tahoma"); // TODO: the handset's small/medium/large font pixel sizes
    sched::Config config;
    config.threads = sched::Threads::Services;
    config.canvas = [] { return static_cast<Canvas*>(canvas()); };
    config.run = portRun;
    Displayable::commandHook = portCommandAction; // a Form's or Alert's commands (gen/game_port.h)
    // the canvas's Runnable, the MIDlet's own (a MIDlet that implements Runnable), or a java.util.Timer's
    // thread (OracleThread.start does the same)
    config.isGameThread = [](const Ref<Object>& r) {
        return jinstanceof<PortCanvas>(r) || jinstanceof<PortMidlet>(r) || jinstanceof<TimerThread>(r);
    };
    config.recordPaint = [] { return inGameplay(); };
    config.inputAtBlock = kInputAtBlock; // port.json oracle.input
    config.frameMs = kFrameMs; // port.json oracle.frame_ms
    config.audioMixed = kAudioMixed; // port.json oracle.audio
    sched::install(config);
    sched::setInterpolation(g_options.interpolation);
    portClinitAll();
#if GAME_INPUT_BUFFER
    PortConfig::inputBuffer = g_options.inputBuffer; // after the class initializers reset it
#endif
    sched::ensureScreen(g_options.screenWidth, kBaseHeight);
    (void)randomSeed; // the game seeds java.util.Random from the (deterministic) game clock
    try {
        g_midlet = jnew<PortMidlet>(); // the constructor may load data (Tomb Raider) and throw without it
        g_midlet->startApp(); // creates the canvas, starts the game thread, setCurrent
        if (kShowNotifyAtStart)
            if (PortCanvas* c = canvas()) c->showNotify(); // setCurrent shows it (port.json oracle.show_notify)
        portClinitLate(); // port.json late_init, where EngineOracle initializes oracle.classes
    } catch (JavaThrow& e) {
        hostLog("startApp: " + jutf8(e.ex->toString()));
        if (g_midlet == nullptr) g_quit = true; // the MIDlet could not be created: a phone would not launch it
    }
    sched::startGameFiber();
}

void tick() {
    if (!g_started || g_quit) return;
    sched::ensureScreen(g_options.screenWidth, kBaseHeight);
    if (!sched::runTick()) g_quit = true;
}

bool renderInterpolated(double alpha) { return g_started && sched::renderInterpolated(alpha); }
Frame frame() { return sched::frame(); }

void keyPressed(int key) {
    if (g_started && sched::screenKey(key, true)) return; // a Form or Alert is current
    if (PortCanvas* c = g_started ? canvas() : nullptr)
        if (GameCanvas::keyEvent(c, key, true)) sched::deliver("keyPressed", [=] { c->keyPressed(key); });
}
void keyReleased(int key) {
    if (g_started && sched::screenKey(key, false)) return;
    if (PortCanvas* c = g_started ? canvas() : nullptr)
        if (GameCanvas::keyEvent(c, key, false)) sched::deliver("keyReleased", [=] { c->keyReleased(key); });
}
#if GAME_POINTER
void pointerPressed(int x, int y) {
    if (PortCanvas* c = g_started ? canvas() : nullptr) sched::deliver("pointerPressed", [=] { c->pointerPressed(x, y); });
}
void pointerDragged(int x, int y) {
    if (PortCanvas* c = g_started ? canvas() : nullptr) sched::deliver("pointerDragged", [=] { c->pointerDragged(x, y); });
}
void pointerReleased(int x, int y) {
    if (PortCanvas* c = g_started ? canvas() : nullptr) sched::deliver("pointerReleased", [=] { c->pointerReleased(x, y); });
}
#endif
void hideNotify() { if (PortCanvas* c = g_started ? canvas() : nullptr) { try { c->hideNotify(); } catch (JavaThrow&) {} } }
void showNotify() { if (PortCanvas* c = g_started ? canvas() : nullptr) { try { c->showNotify(); } catch (JavaThrow&) {} } }
bool finished() { return g_quit; }

void shutdown() {
    if (!g_started || g_quit || g_midlet == nullptr) return;
    try {
        g_midlet->destroyApp(true);
    } catch (JavaThrow&) {
    }
}

double tickSeconds() { return sched::tickSeconds(); }

// TODO: the canvas's state field (port.json oracle.state) and the state(s) that are gameplay.
int gameState() { return g_started ? portState() : -1; } // port.json oracle.state (gen/game_port.h)
int levelIndex() { return -1; }
bool inGameplay() { return false; }
int inputContext() { return inGameplay() ? 1 : 0; }

std::uint64_t stateHash() {
    StateSink sink;
    portCapture(sink, canvas());
    return sink.hash;
}

void dumpState(std::vector<std::string>& lines) {
    StateSink sink;
    sink.lines = &lines;
    portCapture(sink, canvas());
}

std::string describeState() {
    if (!g_started) return "not started";
    return "state=" + std::to_string(gameState()) + " clock=" + std::to_string(sched::clock() - sched::kClockStart);
}

std::string fontMetrics() { return j2me::fontMetrics(); }

} // namespace gameapi
