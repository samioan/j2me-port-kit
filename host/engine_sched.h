// The game thread's schedule and the screen, shared by every port's engine_glue.cpp.
//
// A MIDP game runs on its own thread (the canvas's run()), looping "repaint + serviceRepaints, then
// Thread.yield()/sleep() until the frame time has passed". The port runs that thread as a fiber on a
// deterministic game clock (System.currentTimeMillis):
//
//   Thread.yield()       clock += 1 ms
//   Thread.sleep(n)      clock += max(n, 1) ms
//   serviceRepaints()    paint now, then end the tick
//   repaint()            paint at the next yield/sleep, then end the tick
//   100 ms of clock without a paint also ends a tick, so the host keeps delivering input.
//   Config::frameMs: a tick that ends with a paint lasts at least that long.
//
// A tick is one frame of the original; the host shows it after that much real time. Other threads
// the game starts, by Config::threads (the oracle's oracle.threads, kit/oracle/EngineOracle.java):
//   Services: each runs as a service fiber; at each tick end, in start order, each runs until its
//             next sleep/yield (one slice), which does not advance the clock.
//   Hook:     they are only recorded (others()); Config::boundary services them by hand.
// kit/oracle/OracleThread.java runs the original class files under exactly these rules.
#pragma once
#include "engine_api.h"
#include "jrt.h"
#include "midp.h"

#include <functional>
#include <vector>

namespace j2me::sched {

enum class Threads { Services, Hook };

struct Config {
    Threads threads = Threads::Services;
    // The canvas a pending repaint() paints (null before the game made it).
    std::function<Canvas*()> canvas;
    // Runs a started Runnable (the generated classes share no run() base; dispatch by type).
    std::function<void(const Ref<Object>&)> run;
    // Whether a started Runnable is the game's own thread; the first one that is becomes the game
    // fiber. Default: the first thread started.
    std::function<bool(const Ref<Object>&)> isGameThread;
    // Per-game work at every tick end, after the service slices (Hook mode: service others()).
    std::function<void()> boundary;
    // Whether this paint is recorded for in-between frames (interpolation on): usually "in gameplay",
    // the screens that redraw themselves completely every frame.
    std::function<bool()> recordPaint;
    // The handset is portrait and the game draws its landscape picture turned a quarter turn
    // clockwise (landscape (x, y) at portrait (screen width - 1 - y, x)): frame() turns it back, so
    // the host sees landscape. The glue makes the screen portrait (ensureScreen(height, width)) and
    // sends touches as (portrait width - y, x) (port.json oracle.pointer "rotated").
    bool rotated = false;
    // Key and touch events (deliver) wait for the game thread's next sleep or yield and run there,
    // as a phone's event thread delivers them while the game waits, instead of at the tick start.
    // For a game that clears its key latch right after painting (port.json oracle.input "block").
    bool inputAtBlock = false;
    // The phone's shortest frame in ms (port.json oracle.frame_ms; 0 = none): a tick that ends with a
    // paint ends at least this long after the previous one, the time the handset spends drawing. For a
    // game whose loop only sleeps a token 1-2 ms and times everything with currentTimeMillis.
    jlong frameMs = 0;
    // port.json oracle.audio "mixed": sampled audio (WAV) plays on its own channel beside the music
    // (midp.h g_audioMixed), for a handset that mixed them; an effect no longer stops the music.
    bool audioMixed = false;
};

constexpr jlong kClockStart = 1000000; // any value; games only use differences
constexpr jlong kIdleTickMs = 100;

// Sets the Thread/Canvas hooks and the clock. Call once, before the game's static initializers.
void install(const Config& config);
// Creates the game fiber (after the MIDlet's startApp started the game thread).
void startGameFiber();
// Runs the game thread until its next frame (or 100 ms of its clock). Returns false once it ended.
bool runTick();
bool threadDone();
jlong clock();                 // the game clock (starts at kClockStart)
double tickSeconds();          // game-clock length of the tick just run
const std::vector<Ref<Object>>& others(); // Hook mode: threads started but not run

// The screen the canvas paints into: width x height, re-centred when the width changes.
void ensureScreen(int width, int height);
void setInterpolation(bool on); // record paints for renderInterpolated (off drops the recording)
bool renderInterpolated(double alpha);
gameapi::Frame frame();
// Delivers a host event to the game with the clock set, logging an uncaught Java exception.
// Runs an event handler (key, touch) now, or with Config::inputAtBlock at the game thread's next
// sleep/yield; `call` must then capture by value.
void deliver(const char* what, const std::function<void()>& call);
// While a high-level screen (midp.h Screen: Form, Alert) is current, a key goes to it (typing,
// its commands) instead of the canvas: delivers it there and returns true. The glue calls it first.
bool screenKey(int key, bool down);

} // namespace j2me::sched
