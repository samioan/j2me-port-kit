#include <algorithm>
// Headless driver for the translated engine: scripted input, per-tick state fingerprints and
// frame captures. j2pk oracle compares its trace with the original class files
// (kit/oracle/EngineOracle.java).
#include "engine_api.h"
namespace j2me { void fontMetricsChars(const std::vector<int>& chars); } // runtime/midp.h
#include "host_util.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace j2me { extern std::FILE* g_callTrace; }  // runtime/jrt.h: J2ME_CALL writes here when open

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
namespace j2me { extern void (*g_throwHook)(const char* kind); }
// --trace-throws: print where each Java exception is raised (needs a build with debug information).
static int g_traceBudget = 0;
static void traceThrow(const char* kind) {
    if (g_traceBudget <= 0) return;
    --g_traceBudget;
    static bool ready = false;
    HANDLE process = GetCurrentProcess();
    if (!ready) { SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES); SymInitialize(process, nullptr, TRUE); ready = true; }
    void* frames[24];
    USHORT n = CaptureStackBackTrace(2, 24, frames, nullptr);
    std::fprintf(stderr, "[throw] %s\n", kind);
    for (USHORT i = 0; i < n && i < 10; ++i) {
        char buffer[sizeof(SYMBOL_INFO) + 256] = {};
        SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        IMAGEHLP_LINE64 line = {};
        line.SizeOfStruct = sizeof(line);
        DWORD displacement = 0;
        const bool named = SymFromAddr(process, reinterpret_cast<DWORD64>(frames[i]), nullptr, symbol) != 0;
        const bool located = SymGetLineFromAddr64(process, reinterpret_cast<DWORD64>(frames[i]), &displacement, &line) != 0;
        std::fprintf(stderr, "    %s", named ? symbol->Name : "?");
        if (located) {
            const char* file = std::strrchr(line.FileName, '\\');
            std::fprintf(stderr, " (%s:%lu)", file ? file + 1 : line.FileName, line.LineNumber);
        }
        std::fprintf(stderr, "\n");
    }
}
#endif

namespace {
std::string g_data = j2mehost::kCheckDataDir;
std::map<std::string, std::vector<std::uint8_t>> g_saves;
std::string g_saveIn, g_saveOut;
bool g_audio[2] = {}; // per channel (midp.h AudioChannel): started and not stopped
std::ofstream g_audioLog;   // --audio-log: what the game starts and stops, and where in the data
int g_tick = 0;
bool g_quiet = false;
// --sample-settings: stand-in pages and rows, so a port's options screen (PortMenu) can be checked in
// screenshots; the real pages come from the host (host_core.cpp).
bool g_samplePages = false;
// --hide-game-touch: a touch game's own on-screen buttons hidden (GAME'S TOUCH CONTROLS HIDE), for screenshots;
// changes what the game draws and hit-tests, so never with the oracle.
bool g_gameTouch = true;
int g_sampleValue[4][4] = {};
const char* const kSampleRows[4][4] = {{"FULLSCREEN", "WIDTH", "SMOOTH MOTION", "FRAME RATE"},
                                       {"MUSIC VOLUME", "SOUND", "", ""},
                                       {"UP", "DOWN", "LEFT", "RIGHT"},
                                       {"FIRE", "PAUSE", "", ""}};
const char* const kSamplePages[4] = {"DISPLAY", "AUDIO", "KEYBOARD", "GAMEPAD"};
int sampleRows(int page) {
    int n = 0;
    while (n < 4 && kSampleRows[page][n][0]) ++n;
    return n;
}
const char* const kSaveName = j2mehost::kSaveRecord;

bool readFile(const std::string& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}
}

namespace j2me {
bool hostReadResource(const std::string& name, std::vector<std::uint8_t>& out) { return readFile(g_data + "/" + name, out); }
void hostLog(const std::string& line) { if (!g_quiet) std::fprintf(stderr, "[game] %s\n", line.c_str()); }
bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out) {
    auto it = g_saves.find(name);
    if (it == g_saves.end()) return false;
    out = it->second;
    return true;
}
bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data) {
    g_saves[name] = data;
    return true;
}
// The oracle's Player stays "started" until stopped; mirror that so both sides take the same branches.
void hostAudioStart(const std::vector<std::uint8_t>& data, int, int loops, int gain, int channel, std::int64_t startUs) {
    g_audio[channel & 1] = true;
    if (g_audioLog.is_open())
        g_audioLog << g_tick << " start channel=" << channel << " bytes=" << data.size() << " us=" << startUs << " loops=" << loops << " gain=" << gain << '\n';
}
bool hostDeleteSave(const std::string& name) { return g_saves.erase(name) > 0; }
std::vector<std::string> hostListSaves() {
    std::vector<std::string> out;
    for (const auto& kv : g_saves) out.push_back(kv.first);
    return out;
}
std::string hostAppProperty(const std::string& key) {
    const char* v = j2mehost::appProperty(key);  // the game's manifest (game_host.h), as the oracle's SYS_PROPS
    return v ? v : "";
}
// As the hosts (host_win32/sdl/android): the platform, and English (OracleSyst the same).
std::string hostSystemProperty(const std::string& key) {
    if (key == "microedition.platform") return j2mehost::kPlatform;
    if (key == "microedition.locale") return "en";
    return "";
}
void hostAudioGain(int gain, int channel) {
    if (g_audioLog.is_open()) g_audioLog << g_tick << " gain=" << gain << " channel=" << channel << '\n';
}
void hostAudioStop(int channel) {
    if (g_audio[channel & 1] && g_audioLog.is_open()) g_audioLog << g_tick << " stop channel=" << channel << '\n';
    g_audio[channel & 1] = false;
}
bool hostAudioPlaying(int channel) { return g_audio[channel & 1]; }
// No host settings in the headless driver: the options menu shows empty pages, or stand-ins (--sample-settings).
#ifndef _WIN32
bool hostFontMetrics(const std::string&, int, int, int&, int&) { return false; }
bool hostGlyph(const std::string&, int, int, char16_t, int, int&, int&, std::vector<std::uint8_t>&) { return false; }
#endif
int hostPageCount() { return g_samplePages ? 4 : 0; }
std::string hostPageName(int page) { return g_samplePages && page >= 0 && page < 4 ? kSamplePages[page] : std::string(); }
int hostSettingCount(int page) { return g_samplePages && page >= 0 && page < 4 ? sampleRows(page) : 0; }
std::string hostSettingName(int page, int i) { return hostSettingCount(page) > i && i >= 0 ? kSampleRows[page][i] : std::string(); }
std::string hostSettingValue(int page, int i) { return hostSettingCount(page) > i && i >= 0 ? std::to_string(g_sampleValue[page][i]) : std::string(); }
void hostSettingChange(int page, int i, int direction) {
    if (hostSettingCount(page) > i && i >= 0) g_sampleValue[page][i] += direction == 0 ? 1 : direction;
}
bool hostSettingCapturing() { return false; }
void hostSettingsClosed() {}
bool hostGameTouchControls() { return g_gameTouch; }  // as the oracle: the game's own touch controls always
}

static void writePpm(const std::string& path) {
    gameapi::Frame f = gameapi::frame();
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << f.width << " " << f.height << "\n255\n";
    for (int i = 0; i < f.width * f.height; ++i) {
        std::uint32_t p = f.pixels[i];
        char rgb[3] = {static_cast<char>(p >> 16), static_cast<char>(p >> 8), static_cast<char>(p)};
        out.write(rgb, 3);
    }
}

int main(int argc, char** argv) {
    int ticks = 100, dumpTick = -1, callsTick = -1, width = gameapi::kBaseWidth;
    long long seed = 12345;
    std::string script, trace, dumpPath, fontsPath, callsPath, fontChars;
    std::multimap<int, std::string> shots;
    bool describe = false, interpolation = false, inputBuffer = false, verifyReplay = false, optionsMenu = false, portrait = false;
    std::multimap<int, std::string> midShots;
    long long replayChecked = 0, replayMismatch = 0, replayFrames = 0;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--data") g_data = next();
        else if (a == "--ticks") ticks = std::atoi(next().c_str());
        else if (a == "--seed") seed = std::atoll(next().c_str());
        else if (a == "--script") script = next();
        else if (a == "--trace") trace = next();
        else if (a == "--width") width = std::atoi(next().c_str());
        else if (a == "--dump") { dumpTick = std::atoi(next().c_str()); dumpPath = next(); }
        else if (a == "--calls") { callsTick = std::atoi(next().c_str()); callsPath = next(); }
        else if (a == "--shot") { int t = std::atoi(next().c_str()); shots.emplace(t, next()); }
        else if (a == "--save-in") g_saveIn = next();
        else if (a == "--save-out") g_saveOut = next();
        else if (a == "--describe") describe = true;
        else if (a == "--audio-log") g_audioLog.open(next(), std::ios::binary);
#ifdef _WIN32
        else if (a == "--trace-throws") { g_traceBudget = std::atoi(next().c_str()); j2me::g_throwHook = traceThrow; }
#endif
        else if (a == "--interpolation") interpolation = true;
        else if (a == "--input-buffer") inputBuffer = true; // the PC input buffer (GAME_INPUT_BUFFER ports): changes play
        else if (a == "--verify-replay") { interpolation = true; verifyReplay = true; }
        else if (a == "--mid-shot") { int t = std::atoi(next().c_str()); midShots.emplace(t, next()); interpolation = true; }
        else if (a == "--quiet") g_quiet = true;
        else if (a == "--font-metrics") fontsPath = next(); // for the oracle's Font
        else if (a == "--font-chars") fontChars = next(); // characters past 256 the metrics list (j2pk oracle)
        else if (a == "--pointer") portrait = next() == "portrait"; // port.json oracle.pointer
        else if (a == "--options-menu") optionsMenu = true; // the desktop configuration: OPTIONS entry and desktopFixes
        else if (a == "--sample-settings") g_samplePages = true; // stand-in settings pages for the options screen
        else if (a == "--hide-game-touch") g_gameTouch = false; // the game's own touch buttons hidden (screenshots)
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (!g_saveIn.empty()) {
        std::vector<std::uint8_t> bytes;
        if (!readFile(g_saveIn, bytes)) { std::fprintf(stderr, "cannot read %s\n", g_saveIn.c_str()); return 2; }
        g_saves[kSaveName] = bytes;
    }
    // script lines: "<tick> <+|-> <midpKeyCode>" or "<tick> <P|D|R> <x> <y>" (pointer press, drag,
    // release at screen pixels; --pointer portrait delivers (height - y, x) like the oracle)
    struct Event { char op; int a, b; };
    std::multimap<int, Event> events;
    if (!script.empty()) {
        std::ifstream in(script);
        if (!in) { std::fprintf(stderr, "cannot read %s\n", script.c_str()); return 2; }
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            int t, a, b = 0;
            std::string op;
            if (!(ls >> t >> op >> a) || op.size() != 1) continue;
            if (op == "P" || op == "D" || op == "R") {
                if (!(ls >> b)) continue;
                if (!GAME_POINTER) { std::fprintf(stderr, "%s: pointer events, but game_host.h has GAME_POINTER 0\n", script.c_str()); return 2; }
                if (portrait) { int x = a; a = gameapi::kBaseHeight - b; b = x; }
            }
            events.emplace(t, Event{op[0], a, b});
        }
    }
    gameapi::Options options;
    options.screenWidth = width;
    options.interpolation = interpolation;
    options.inputBuffer = inputBuffer;
    options.optionsMenu = optionsMenu;
    gameapi::configure(options);
    gameapi::start(seed, true);
    if (!fontsPath.empty()) {
        if (!fontChars.empty()) {
            std::ifstream in(fontChars);
            std::vector<int> chars;
            for (int c; in >> c;) chars.push_back(c);
            j2me::fontMetricsChars(chars);
        }
        std::ofstream out(fontsPath, std::ios::binary);
        out << gameapi::fontMetrics();
        if (ticks == 0) return 0;
    }
    std::ofstream traceOut;
    if (!trace.empty()) traceOut.open(trace, std::ios::binary);
    for (int t = 0; t < ticks && !gameapi::finished(); ++t) {
        g_tick = t;
        if (t == callsTick) j2me::g_callTrace = std::fopen(callsPath.c_str(), "wb");
        auto range = events.equal_range(t);
        for (auto it = range.first; it != range.second; ++it) {
            const Event& e = it->second;
            switch (e.op) {
                case '+': gameapi::keyPressed(e.a); break;
                case '-': gameapi::keyReleased(e.a); break;
#if GAME_POINTER
                case 'P': gameapi::pointerPressed(e.a, e.b); break;
                case 'D': gameapi::pointerDragged(e.a, e.b); break;
                case 'R': gameapi::pointerReleased(e.a, e.b); break;
#endif
            }
        }
        gameapi::tick();
        if (t == callsTick && j2me::g_callTrace) { std::fclose(j2me::g_callTrace); j2me::g_callTrace = nullptr; }
        if (traceOut.is_open()) traceOut << t << ' ' << gameapi::stateHash() << ' ' << gameapi::gameState() << '\n';
        if (t == dumpTick) {
            std::vector<std::string> lines;
            gameapi::dumpState(lines);
            std::ofstream out(dumpPath, std::ios::binary);
            for (const auto& l : lines) out << l << '\n';
        }
        if (verifyReplay) {
            // Replaying a tick's recorded draw calls at alpha 1 must reproduce the tick's own frame exactly,
            // and every in-between frame must replay without error.
            gameapi::Frame tickFrame = gameapi::frame();
            std::vector<std::uint32_t> expected(tickFrame.pixels, tickFrame.pixels + tickFrame.width * tickFrame.height);
            for (double alpha : {0.25, 0.5, 0.75}) if (gameapi::renderInterpolated(alpha)) ++replayFrames;
            if (gameapi::renderInterpolated(1.0)) {
                gameapi::Frame f = gameapi::frame();
                ++replayChecked;
                if (std::memcmp(expected.data(), f.pixels, expected.size() * sizeof(std::uint32_t)) != 0) {
                    if (++replayMismatch <= 3) { std::fprintf(stderr, "replay mismatch at tick %d\n", t); int x0 = f.width, y0 = f.height, x1 = -1, y1 = -1, n = 0;
                        for (int y = 0; y < f.height; ++y) for (int x = 0; x < f.width; ++x)
                            if (expected[y * f.width + x] != f.pixels[y * f.width + x]) { ++n; x0 = (std::min)(x0, x); y0 = (std::min)(y0, y); x1 = (std::max)(x1, x); y1 = (std::max)(y1, y); }
                        std::fprintf(stderr, "  %d pixels differ in (%d,%d)-(%d,%d)\n", n, x0, y0, x1, y1); writePpm("replay-mismatch-" + std::to_string(t) + ".ppm"); }
                }
            }
        }
        auto midRange = midShots.equal_range(t);
        for (auto it = midRange.first; it != midRange.second; ++it)
            if (gameapi::renderInterpolated(0.5)) writePpm(it->second);
        auto shotRange = shots.equal_range(t);
        for (auto it = shotRange.first; it != shotRange.second; ++it) writePpm(it->second);
        if (describe && (t % 50 == 0 || t == ticks - 1)) std::printf("%d %s\n", t, gameapi::describeState().c_str());
    }
    if (verifyReplay) {
        std::printf("replay: %lld world ticks reproduced exactly at alpha 1, %lld mismatches, %lld in-between frames\n",
                    replayChecked - replayMismatch, replayMismatch, replayFrames);
        if (replayMismatch || replayChecked == 0) return 1;
    }
    if (!g_saveOut.empty() && g_saves.count(kSaveName)) {
        std::ofstream out(g_saveOut, std::ios::binary);
        const auto& bytes = g_saves[kSaveName];
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    return 0;
}
