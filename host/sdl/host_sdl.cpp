// SDL2 host for a translated J2ME engine: Linux, macOS and the PS Vita (VitaSDK). The same role as
// host_win32.cpp: a window (the whole screen on the Vita), scaling, timing, keyboard, gamepads
// (SDL_GameController, XInput positions), the mouse or touch screen as the phone's touch screen for
// GAME_POINTER games, music through the software synthesizer (soft_synth.cpp), the MIDP fonts
// through FreeType (ft_fonts.cpp), the save records and the JAR. Settings, the in-game options pages
// and the input layer are host_core.cpp's, so settings.ini, the key names and the menus are the same
// as on Windows and Android.
//
// Files:
//   Linux    ~/.local/share/<kUserFolder>/   settings.ini and the save records (SDL_GetPrefPath)
//   macOS    ~/Library/Application Support/<kUserFolder>/
//   PS Vita  ux0:data/<kUserFolder>/          also where the player puts the JAR (any *.jar)
// The JAR: --jar FILE, a *.jar beside the program (on the Vita: in the data folder, or game.jar
// bundled in the VPK), the one chosen last time, an extracted data folder, else a file chooser
// (zenity or kdialog on Linux, the Finder's on macOS).
#include "engine_api.h"
#include "ft_fonts.h"
#include "host_core.h"
#include "host_midi.h"
#include "host_util.h"
#include "soft_synth.h"

#include <SDL.h>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef __vita__
// newlib's heap for the game (the default is small); the rest stays for the GPU and the system.
extern "C" {
int _newlib_heap_size_user = 192 * 1024 * 1024;
}
#endif

using namespace j2mehost;

namespace {

#ifdef __vita__
constexpr bool kVita = true;
#else
constexpr bool kVita = false;
#endif

// ---------------------------------------------------------------- files

bool readFile(const std::string& path, std::vector<std::uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(size > 0 ? static_cast<std::size_t>(size) : 0);
    std::size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    return got == out.size();
}
bool writeFile(const std::string& path, const void* data, std::size_t size) {
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    std::size_t put = size ? std::fwrite(data, 1, size, f) : 0;
    bool ok = put == size && std::fflush(f) == 0;
#ifndef __vita__
    ok = ok && fsync(fileno(f)) == 0;
#endif
    std::fclose(f);
    if (!ok) { std::remove(tmp.c_str()); return false; }
#ifdef __vita__
    std::remove(path.c_str());  // the Vita's rename does not replace
#endif
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
bool exists(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0; }
bool isDirectory(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
std::vector<std::string> listDir(const std::string& dir) {
    std::vector<std::string> out;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* ent = readdir(d)) {
            const std::string name = ent->d_name;
            if (name != "." && name != "..") out.push_back(name);
        }
        closedir(d);
    }
    std::sort(out.begin(), out.end());
    return out;
}
bool endsWith(const std::string& s, const char* suffix) {
    const std::size_t n = std::strlen(suffix);
    if (s.size() < n) return false;
    for (std::size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(s[s.size() - n + i])) != suffix[i]) return false;
    return true;
}
std::string withoutSlash(std::string p) {
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
}

std::string exeDir() {
    char* base = SDL_GetBasePath();
    std::string dir = base ? withoutSlash(base) : ".";
    SDL_free(base);
    return dir;
}
std::string userDir() {
    const std::string folder = utf8(kUserFolder);
#ifdef __vita__
    mkdir("ux0:data", 0777);
    const std::string dir = "ux0:data/" + folder;
    mkdir(dir.c_str(), 0777);
    return dir;
#else
    char* pref = SDL_GetPrefPath(nullptr, folder.c_str());
    std::string dir = pref ? withoutSlash(pref) : exeDir();
    SDL_free(pref);
    return dir;
#endif
}

double now() { return static_cast<double>(SDL_GetPerformanceCounter()) / static_cast<double>(SDL_GetPerformanceFrequency()); }

// ---------------------------------------------------------------- global host state

std::string g_settingsPath, g_saveDir, g_dataDir;
std::map<std::string, std::vector<std::uint8_t>> g_jar;
SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
bool g_quit = false, g_active = true, g_started = false;
std::vector<std::string> g_log;
std::multimap<long long, std::pair<bool, int>> g_autoplay;
long long g_tickCount = 0;

void logLine(const std::string& line) {
    if (g_log.size() < 2000) g_log.push_back(line);
    SDL_Log("[j2me] %s", line.c_str());
}

void message(const std::string& text, bool error = false) {
    logLine(text);
    SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, utf8(kTitle).c_str(), text.c_str(), g_window);
}
// Two buttons; true for the first.
bool ask(const std::string& text, const char* yes, const char* no) {
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, yes},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, no},
    };
    const std::string title = utf8(kTitle);
    SDL_MessageBoxData data = {SDL_MESSAGEBOX_WARNING, g_window, title.c_str(), text.c_str(), 2, buttons, nullptr};
    int choice = 0;
    if (SDL_ShowMessageBox(&data, &choice) != 0) return false;
    return choice == 1;
}

// ---------------------------------------------------------------- music

// One sound at a time, as on Windows: MIDI and Nokia ringing tones through the software synthesizer,
// WAV as it is. The song cache keeps parsed songs by content.
struct Music {
    SDL_AudioDeviceID device = 0;
    std::unique_ptr<SoftSynth> synth;
    std::map<std::size_t, std::shared_ptr<const MidiSong>> songs;

    static void callback(void* user, Uint8* stream, int len) {
        auto* self = static_cast<Music*>(user);
        self->synth->render(reinterpret_cast<float*>(stream), len / static_cast<int>(2 * sizeof(float)));
    }
    void open() {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { logLine(std::string("audio: ") + SDL_GetError()); return; }
        SDL_AudioSpec want = {}, have = {};
        want.freq = kVita ? 48000 : 44100;
        want.format = AUDIO_F32SYS;
        want.channels = 2;
        want.samples = kVita ? 1024 : 1024;
        want.callback = callback;
        want.userdata = this;
        synth = std::make_unique<SoftSynth>(want.freq);
        device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
        if (!device) { logLine(std::string("audio: ") + SDL_GetError()); return; }
        if (have.freq != want.freq) {
            SDL_LockAudioDevice(device);
            synth = std::make_unique<SoftSynth>(have.freq);
            SDL_UnlockAudioDevice(device);
        }
        applyVolume();
        SDL_PauseAudioDevice(device, 0);
    }
    void close() {
        if (device) SDL_CloseAudioDevice(device);
        device = 0;
    }
    void applyVolume() { if (synth) synth->setVolume(g_settings.mute ? 0 : g_settings.volume); }
    // the runtime channel (midp.h AudioChannel) using the song and the WAV
    int songChannel = -1, waveChannel = -1;
    void stop() { if (synth) synth->stop(); songChannel = waveChannel = -1; }
    void stop(int channel) {
        if (!synth) return;
        if (songChannel == channel) { synth->stopSong(); songChannel = -1; }
        if (waveChannel == channel) { synth->stopWave(); waveChannel = -1; }
    }
    void setGain(int gain, int channel) {
        if (!synth) return;
        if (songChannel == channel) synth->setSongGain(gain);
        if (waveChannel == channel) synth->setWaveGain(gain);
    }
    bool playing(int channel) const {
        return synth && ((songChannel == channel && synth->songPlaying()) || (waveChannel == channel && synth->wavePlaying()));
    }
    void start(const std::vector<std::uint8_t>& data, int kind, int loops, int gain, int channel, double startMs) {
        if (!synth) return;
        stop(channel);
        if (data.size() >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0 && std::memcmp(data.data() + 8, "WAVE", 4) == 0) {
            if (waveChannel >= 0) stop(waveChannel);
            std::string error;
            if (!synth->playWave(data, loops, error, gain)) { logLine("music: " + error); return; }
            waveChannel = channel;
            return;
        }
        if (songChannel >= 0) stop(songChannel);
        const std::size_t key = std::hash<std::string_view>()(std::string_view(reinterpret_cast<const char*>(data.data()), data.size()));
        auto it = songs.find(key);
        if (it == songs.end()) {
            auto song = std::make_shared<MidiSong>();
            std::string error;
            const bool ok = kind == 2 ? parseNokiaTone(data, *song, error) : parseMidi(data, *song, error);
            if (!ok) { logLine("music: " + error); return; }
            it = songs.emplace(key, std::move(song)).first;
        }
        synth->play(it->second, loops, startMs, gain);
        songChannel = channel;
    }
} g_music;

} // namespace

// ---------------------------------------------------------------- engine host hooks

namespace j2me {
bool hostReadResource(const std::string& name, std::vector<std::uint8_t>& out) {
    if (!g_jar.empty()) {
        auto it = g_jar.find(name);
        if (it == g_jar.end()) return false;
        out = it->second;
        return true;
    }
    return !g_dataDir.empty() && readFile(g_dataDir + "/" + name, out);
}
void hostLog(const std::string& line) { logLine(line); }
bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out) { return readFile(g_saveDir + "/" + name, out); }
bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data) {
    return writeFile(g_saveDir + "/" + name, data.data(), data.size());
}
bool hostDeleteSave(const std::string& name) { return std::remove((g_saveDir + "/" + name).c_str()) == 0; }
// The record stores in the save folder: the files the runtime wrote (they start with "PRMS").
std::vector<std::string> hostListSaves() {
    std::vector<std::string> out;
    for (const auto& name : listDir(g_saveDir)) {
        std::vector<std::uint8_t> bytes;
        if (readFile(g_saveDir + "/" + name, bytes) && bytes.size() >= 4 && std::memcmp(bytes.data(), "PRMS", 4) == 0) out.push_back(name);
    }
    return out;
}
std::string hostAppProperty(const std::string& key) {
    const char* v = j2mehost::appProperty(key);
    return v ? v : "";
}
std::string hostSystemProperty(const std::string& key) {
    if (key == "microedition.platform") return j2mehost::kPlatform;
    if (key == "microedition.configuration") return "CLDC-1.0";
    if (key == "microedition.profiles") return "MIDP-2.0";
    if (key == "microedition.locale") return "en";
    return "";
}
void hostAudioStart(const std::vector<std::uint8_t>& data, int kind, int loops, int gain, int channel, std::int64_t startUs) {
    g_music.start(data, kind, loops, gain, channel, static_cast<double>(startUs) / 1000.0);
}
void hostAudioGain(int gain, int channel) { g_music.setGain(gain, channel); }
void hostAudioStop(int channel) { g_music.stop(channel); }
bool hostAudioPlaying(int channel) { return g_music.playing(channel); }
} // namespace j2me

namespace {

int displayRefresh() {
    SDL_DisplayMode mode;
    const int display = g_window ? std::max(0, SDL_GetWindowDisplayIndex(g_window)) : 0;
    if (SDL_GetCurrentDisplayMode(display, &mode) == 0 && mode.refresh_rate > 1) return mode.refresh_rate;
    return 60;
}

void setFullscreen(bool on) {
    g_settings.fullscreen = on;
    if (kVita || !g_window) return;
    SDL_SetWindowFullscreen(g_window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!GAME_POINTER) SDL_ShowCursor(on ? SDL_DISABLE : SDL_ENABLE);  // a touch game keeps the pointer
}

void outputSize(int& w, int& h) {
    w = h = 0;
    if (g_renderer) SDL_GetRendererOutputSize(g_renderer, &w, &h);
}

} // namespace

// ---------------------------------------------------------------- platform hooks (host_core.h)

namespace j2mehost::platform {
double now() { return ::now(); }
int displayRefresh() { return ::displayRefresh(); }
void gameArea(int& width, int& height) { outputSize(width, height); }
void setFullscreen(bool on) { ::setFullscreen(on); }
void applyOrientation() {}
void applyVolume() { g_music.applyVolume(); }
bool writeSettings(const std::string& text) { return writeFile(g_settingsPath, text.data(), text.size()); }
void touchEditLayout() {}
void touchLayoutChanged() {}
} // namespace j2mehost::platform

namespace {

// ---------------------------------------------------------------- game data

bool dataDirValid(const std::string& dir) {
    for (const auto& f : requiredDataFiles()) if (!exists(dir + "/" + f)) return false;
    return true;
}

// Loads a JAR into memory. Empty on success, otherwise a message for the user.
std::string loadJar(const std::string& path, bool interactive) {
    std::vector<std::uint8_t> bytes;
    if (!readFile(path, bytes)) return "The file could not be read.";
    std::vector<ZipEntry> entries;
    std::string error;
    if (!readZip(bytes, entries, error)) return "This is not a readable JAR (" + error + ").";
    std::map<std::string, std::vector<std::uint8_t>> files;
    for (auto& e : entries) {
        if (e.name.size() > 6 && e.name.compare(e.name.size() - 6, 6, ".class") == 0) continue;
        files[e.name] = std::move(e.data);
    }
    for (const auto& f : requiredDataFiles())
        if (!files.count(f)) return std::string("This JAR is not ") + kExpectedJarName + ": it has no '" + f + "' resource.";
    const std::string hash = sha256Hex(bytes);
    if (hash != kExpectedJarSha256 && g_settings.jar != path) {
        if (!interactive) return "";
        if (!ask("This JAR is not the verified build:\n" + std::string(kExpectedJarName) + "\n\nSHA-256: " + hash
                 + "\n\nIt has the expected resource layout, so it may still work, but it has not been tested. Use it anyway?",
                 "Use it", "Cancel"))
            return "Import cancelled.";
    }
    g_jar.swap(files);
    g_dataDir.clear();
    return "";
}

// A file chooser from the desktop: zenity or kdialog on Linux, the Finder's on macOS. "" when cancelled
// or when there is none.
std::string pickJar() {
#if defined(__vita__)
    return "";
#else
    const std::string title = "Select your " + utf8(kTitle) + " JAR";
    std::string safeTitle;
    for (char c : title) if (c != '\'' && c != '"' && c != '\\' && c != '`' && c != '$') safeTitle += c;
#ifdef __APPLE__
    const std::string cmd = "osascript -e 'POSIX path of (choose file with prompt \"" + safeTitle + "\")' 2>/dev/null";
    const char* const cmds[] = {cmd.c_str()};
#else
    const std::string zenity = "zenity --file-selection --title='" + safeTitle + "' --file-filter='J2ME game (*.jar) | *.jar *.JAR' 2>/dev/null";
    const std::string kdialog = "kdialog --title '" + safeTitle + "' --getopenfilename ~ '*.jar' 2>/dev/null";
    const char* const cmds[] = {zenity.c_str(), kdialog.c_str()};
#endif
    for (const char* c : cmds) {
        FILE* p = popen(c, "r");
        if (!p) continue;
        std::string out;
        char buf[1024];
        while (std::fgets(buf, sizeof buf, p)) out += buf;
        const int status = pclose(p);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        if (!out.empty()) return out;
        if (status == 0 || (status >> 8) == 1) return "";  // the chooser ran and was cancelled
    }
    return "";
#endif
}

bool locateData(const std::string& explicitData, const std::string& explicitJar) {
    if (!explicitData.empty()) {
        if (isDirectory(explicitData) && dataDirValid(explicitData)) { g_dataDir = explicitData; return true; }
        if (!isDirectory(explicitData) && loadJar(explicitData, true).empty()) return true;
        message("No game data in:\n" + explicitData, true);
        return false;
    }
    if (!explicitJar.empty()) {
        const std::string err = loadJar(explicitJar, true);
        if (err.empty()) { g_settings.jar = explicitJar; return true; }
        message(err, true);
        return false;
    }
    // 1. a JAR beside the program (the Vita: in the data folder, then the one the VPK carries),
    // 2. the JAR chosen last time, 3. an extracted data folder (developer layouts)
    std::vector<std::string> jarDirs = {exeDir()};
    if (kVita) jarDirs = {g_saveDir, "app0:"};
#ifdef __APPLE__
    jarDirs.push_back(exeDir() + "/../Resources");    // inside the .app
    jarDirs.push_back(exeDir() + "/../../..");        // beside the .app
#endif
    jarDirs.push_back(g_saveDir);
    for (const auto& dir : jarDirs)
        for (const auto& name : listDir(dir))
            if (endsWith(name, ".jar") && loadJar(dir + "/" + name, false).empty() && !g_jar.empty()) return true;
    if (!g_settings.jar.empty() && exists(g_settings.jar) && loadJar(g_settings.jar, false).empty() && !g_jar.empty()) return true;
    std::vector<std::string> dirs = {exeDir() + "/data", g_saveDir + "/data"};
    std::string up = exeDir();
    for (int i = 0; i < 6; ++i) {
        std::string dev = utf8(kDevDataDir);
        std::replace(dev.begin(), dev.end(), '\\', '/');
        dirs.push_back(up + "/" + dev);
        const std::size_t slash = up.find_last_of('/');
        if (slash == std::string::npos || slash == 0) break;
        up = up.substr(0, slash);
    }
    for (const auto& d : dirs) if (isDirectory(d) && dataDirValid(d)) { g_dataDir = d; return true; }

    const std::string needs = utf8(kTitle) + " needs the original game's data, which is not included.\n\n";
    if (kVita) {
        message(needs + "Copy your own " + kExpectedJarName + " to\n" + g_saveDir + "/\n(any name ending in .jar) and start the game again.", true);
        return false;
    }
    if (!ask(needs + "Select your own copy of:\n" + kExpectedJarName + "\n\nYou can also put the JAR in\n" + g_saveDir + "\nor start the game with --jar FILE.",
             "Select...", "Quit"))
        return false;
    for (;;) {
        const std::string path = pickJar();
        if (path.empty()) {
            message("No file chooser is available (zenity or kdialog). Put the JAR in\n" + g_saveDir + "\nor start the game with --jar FILE.", true);
            return false;
        }
        const std::string err = loadJar(path, true);
        if (err.empty()) { g_settings.jar = path; saveSettings(); return true; }
        if (!ask(err + "\n\nChoose another file?", "Choose", "Quit")) return false;
    }
}

// ---------------------------------------------------------------- gamepad

SDL_GameController* g_pad = nullptr;
SDL_JoystickID g_padId = -1;

void openPad(int index) {
    if (g_pad || !SDL_IsGameController(index)) return;
    g_pad = SDL_GameControllerOpen(index);
    if (!g_pad) return;
    g_padId = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pad));
    if (g_started && !kVita) overlay("Gamepad connected");
}
void closePad(SDL_JoystickID id) {
    if (!g_pad || id != g_padId) return;
    SDL_GameControllerClose(g_pad);
    g_pad = nullptr;
    g_padId = -1;
    padDisconnected();
    for (int i = 0; i < SDL_NumJoysticks(); ++i) openPad(i);
}

void pollGamepad() {
    if (!g_pad) return;
    static const std::pair<SDL_GameControllerButton, unsigned> kMap[] = {
        {SDL_CONTROLLER_BUTTON_A, PadA}, {SDL_CONTROLLER_BUTTON_B, PadB}, {SDL_CONTROLLER_BUTTON_X, PadX}, {SDL_CONTROLLER_BUTTON_Y, PadY},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, PadLB}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, PadRB},
        {SDL_CONTROLLER_BUTTON_START, PadStart}, {SDL_CONTROLLER_BUTTON_BACK, PadBack},
        {SDL_CONTROLLER_BUTTON_LEFTSTICK, PadLS}, {SDL_CONTROLLER_BUTTON_RIGHTSTICK, PadRS},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, PadUp}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, PadDown},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, PadLeft}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, PadRight},
    };
    PadState pad;
    for (const auto& [button, bit] : kMap) if (SDL_GameControllerGetButton(g_pad, button)) pad.buttons |= bit;
    if (SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000) pad.buttons |= PadLT;
    if (SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000) pad.buttons |= PadRT;
    pad.lx = std::clamp(SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f, -1.0f, 1.0f);
    pad.ly = std::clamp(-SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f, -1.0f, 1.0f);  // y up
    padUpdate(pad);
}

// ---------------------------------------------------------------- keyboard

// SDL key -> Windows virtual key (host_keys.h), so bindings and settings.ini match the other hosts.
int virtualKey(SDL_Keycode k) {
    if (k >= SDLK_a && k <= SDLK_z) return 'A' + (k - SDLK_a);
    if (k >= SDLK_0 && k <= SDLK_9) return '0' + (k - SDLK_0);
    if (k >= SDLK_F1 && k <= SDLK_F12) return VK_F1 + (k - SDLK_F1);
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return VK_NUMPAD0 + 1 + (k - SDLK_KP_1);
    switch (k) {
        case SDLK_KP_0: return VK_NUMPAD0;
        case SDLK_LEFT: return VK_LEFT;
        case SDLK_RIGHT: return VK_RIGHT;
        case SDLK_UP: return VK_UP;
        case SDLK_DOWN: return VK_DOWN;
        case SDLK_RETURN: case SDLK_KP_ENTER: return VK_RETURN;
        case SDLK_SPACE: return VK_SPACE;
        case SDLK_ESCAPE: return VK_ESCAPE;
        case SDLK_TAB: return VK_TAB;
        case SDLK_BACKSPACE: return VK_BACK;
        case SDLK_DELETE: return VK_DELETE;
        case SDLK_INSERT: return VK_INSERT;
        case SDLK_HOME: return VK_HOME;
        case SDLK_END: return VK_END;
        case SDLK_PAGEUP: return VK_PRIOR;
        case SDLK_PAGEDOWN: return VK_NEXT;
        case SDLK_LSHIFT: case SDLK_RSHIFT: return VK_SHIFT;
        case SDLK_LCTRL: case SDLK_RCTRL: return VK_CONTROL;
        case SDLK_LALT: case SDLK_RALT: return VK_MENU;
        case SDLK_KP_MULTIPLY: return VK_MULTIPLY;
        case SDLK_KP_DIVIDE: return VK_DIVIDE;
        case SDLK_KP_PLUS: return VK_ADD;
        case SDLK_KP_MINUS: return VK_SUBTRACT;
        case SDLK_KP_PERIOD: return VK_DECIMAL;
        case SDLK_COMMA: return VK_OEM_COMMA;
        case SDLK_PERIOD: return VK_OEM_PERIOD;
        case SDLK_SLASH: return VK_OEM_2;
        case SDLK_SEMICOLON: return VK_OEM_1;
        case SDLK_QUOTE: return VK_OEM_7;
        case SDLK_LEFTBRACKET: return VK_OEM_4;
        case SDLK_RIGHTBRACKET: return VK_OEM_6;
        case SDLK_MINUS: return VK_OEM_MINUS;
        case SDLK_EQUALS: return VK_OEM_PLUS;
        default: return 0;
    }
}

// ---------------------------------------------------------------- presentation

const int kFpsPresets[] = {-1, kNativeFps, 30, 60, 120, 144, 240, 0};
SDL_Texture* g_frameTex = nullptr;
int g_texW = 0, g_texH = 0;
bool g_texSmooth = false;
// Where the picture is (output pixels) and the frame's size: the pointer maps through it.
SDL_Rect g_picture = {0, 0, 0, 0};
int g_frameW = 0, g_frameH = 0;

struct TextTexture { SDL_Texture* tex = nullptr; int w = 0, h = 0; };
std::map<std::string, TextTexture> g_texts;

void clearTexts() {
    for (auto& kv : g_texts) SDL_DestroyTexture(kv.second.tex);
    g_texts.clear();
}

const TextTexture* textTexture(const std::string& text, int px) {
    const std::string key = std::to_string(px) + ":" + text;
    auto it = g_texts.find(key);
    if (it != g_texts.end()) return &it->second;
    if (g_texts.size() > 64) clearTexts();
    std::vector<std::uint8_t> alpha;
    int w = 0, h = 0;
    if (!fonts::renderText(text, px, alpha, w, h) || w <= 0 || h <= 0) return nullptr;
    // a dark box behind the text keeps it readable over any picture
    const int pad = std::max(2, px / 5);
    const int bw = w + 2 * pad, bh = h;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(bw) * bh, 0xb0000000u);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const unsigned a = alpha[static_cast<std::size_t>(y) * w + x];
            if (!a) continue;
            // over the box: 255,220,120 at the glyph's coverage
            const unsigned r = (255 * a) / 255, g = (220 * a) / 255, b = (120 * a) / 255;
            const unsigned outA = std::max(0xb0u, a);
            pixels[static_cast<std::size_t>(y) * bw + x + pad] = (outA << 24) | (r << 16) | (g << 8) | b;
        }
    TextTexture t;
    t.tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, bw, bh);
    if (!t.tex) return nullptr;
    SDL_UpdateTexture(t.tex, nullptr, pixels.data(), bw * 4);
    SDL_SetTextureBlendMode(t.tex, SDL_BLENDMODE_BLEND);
    t.w = bw;
    t.h = bh;
    return &(g_texts[key] = t);
}

void present() {
    int cw = 0, ch = 0;
    outputSize(cw, ch);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    gameapi::Frame f = gameapi::frame();
    if (f.pixels && f.width > 0 && cw > 0 && ch > 0) {
        if (!g_frameTex || f.width != g_texW || f.height != g_texH || g_texSmooth != g_settings.smooth) {
            if (g_frameTex) SDL_DestroyTexture(g_frameTex);
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, g_settings.smooth ? "linear" : "nearest");
            g_frameTex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, f.width, f.height);
            g_texW = f.width;
            g_texH = f.height;
            g_texSmooth = g_settings.smooth;
        }
        if (g_frameTex) {
            SDL_UpdateTexture(g_frameTex, nullptr, f.pixels, f.width * 4);
            double scale = std::min(static_cast<double>(cw) / f.width, static_cast<double>(ch) / f.height);
            if (g_settings.integerScale && scale >= 1.0) scale = std::floor(scale);
            const int dw = std::max(1, static_cast<int>(f.width * scale + 0.5)), dh = std::max(1, static_cast<int>(f.height * scale + 0.5));
            g_picture = {(cw - dw) / 2, (ch - dh) / 2, dw, dh};
            g_frameW = f.width;
            g_frameH = f.height;
            SDL_RenderCopy(g_renderer, g_frameTex, nullptr, &g_picture);
        }
    }
    const std::string text = overlayText();
    if (!text.empty()) {
        const int px = std::max(14, std::min(cw, ch) / 32);
        std::stringstream lines(text);
        std::string line;
        int y = 8;
        while (std::getline(lines, line)) {
            if (const TextTexture* t = line.empty() ? nullptr : textTexture(line, px)) {
                const SDL_Rect dst = {8, y, t->w, t->h};
                SDL_RenderCopy(g_renderer, t->tex, nullptr, &dst);
            }
            y += px * 13 / 10;
        }
    }
    SDL_RenderPresent(g_renderer);
}

void helpOverlay() {
    if (kVita) {
        overlay("Settings are in the game: PC OPTIONS in the main menu and the pause menu.\n" + std::string(kControlsHelp), 8.0);
        return;
    }
    overlay("Settings are in the game: PC OPTIONS in the main menu and the pause menu (display, audio, keyboard, gamepad, controls).\n"
            + std::string(kControlsHelp) +
            "Shortcuts: F1 help  F8 width  F9 frame rate  F10 smooth motion  F11 fullscreen  F6 mute  F3 fps", 8.0);
}

void hostKey(int vk) {
    switch (vk) {
        case VK_F1: helpOverlay(); break;
        case VK_F1 + 2: g_settings.showFps = !g_settings.showFps; break;
        case VK_F1 + 4: overlay(saveSettings() ? "Settings saved" : "Could not save settings"); break;
        case VK_F1 + 5:
            g_settings.mute = !g_settings.mute;
            g_music.applyVolume();
            overlay(g_settings.mute ? "Music muted" : "Music on");
            break;
        case VK_F1 + 7: {
            int i = 0;
            for (int k = 0; k < static_cast<int>(std::size(kWidthChoices)); ++k) if (kWidthChoices[k] == g_settings.width) i = k;
            g_settings.width = kWidthChoices[(i + 1) % std::size(kWidthChoices)];
            applyLogicalWidth();
            overlay(g_settings.width == 0 ? "Width: auto (" + std::to_string(g_logicalWidth) + ", follows the window)"
                                          : "Width: " + std::to_string(g_settings.width) + (g_settings.width == kBaseW ? " (original)" : ""));
            break;
        }
        case VK_F1 + 8: {
            int i = 0;
            for (int k = 0; k < static_cast<int>(std::size(kFpsPresets)); ++k) if (kFpsPresets[k] == g_settings.fps) i = k;
            g_settings.fps = kFpsPresets[(i + 1) % std::size(kFpsPresets)];
            overlay("Frame rate: " + describeFps());
            break;
        }
        case VK_F1 + 9:
            g_settings.interpolation = !g_settings.interpolation;
            reconfigure();
            overlay(g_settings.interpolation ? "Interpolation on" : "Interpolation off (original motion)");
            break;
        case VK_F1 + 10: setFullscreen(!g_settings.fullscreen); break;
        default: break;
    }
}

// ---------------------------------------------------------------- pointer (touch games)

bool g_pointerDown = false;
SDL_FingerID g_finger = 0;
bool g_fingerDown = false;

[[maybe_unused]] bool toGame(int ox, int oy, int& x, int& y, bool& inside) {
    if (g_picture.w <= 0 || g_picture.h <= 0 || g_frameW <= 0) return false;
    inside = ox >= g_picture.x && oy >= g_picture.y && ox < g_picture.x + g_picture.w && oy < g_picture.y + g_picture.h;
    x = std::clamp((ox - g_picture.x) * g_frameW / g_picture.w, 0, g_frameW - 1);
    y = std::clamp((oy - g_picture.y) * g_frameH / g_picture.h, 0, g_frameH - 1);
    return true;
}
// Window coordinates (points) -> output pixels (HiDPI on macOS).
void windowToOutput(int wx, int wy, int& ox, int& oy) {
    int ww = 1, wh = 1, cw = 1, ch = 1;
    SDL_GetWindowSize(g_window, &ww, &wh);
    outputSize(cw, ch);
    ox = ww > 0 ? wx * cw / ww : wx;
    oy = wh > 0 ? wy * ch / wh : wy;
}
void pointer(char op, int ox, int oy) {
#if GAME_POINTER
    int x, y;
    bool inside = false;
    if (!toGame(ox, oy, x, y, inside)) return;
    if (op == 'P' && inside && !g_pointerDown) { g_pointerDown = true; noteInputDevice(InputDevice::Touch); gameapi::pointerPressed(x, y); }
    else if (op == 'D' && g_pointerDown) gameapi::pointerDragged(x, y);
    else if (op == 'R' && g_pointerDown) { g_pointerDown = false; gameapi::pointerReleased(x, y); }
#else
    (void)op, (void)ox, (void)oy;
#endif
}

void setActive(bool active) {
    if (active == g_active) return;
    g_active = active;
    releaseAll();
    if (!g_started) return;
    if (active) gameapi::showNotify();
    else gameapi::hideNotify();
}

void handleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_QUIT: g_quit = true; break;
        case SDL_WINDOWEVENT:
            switch (e.window.event) {
                case SDL_WINDOWEVENT_SIZE_CHANGED: if (g_started) applyLogicalWidth(); break;
                case SDL_WINDOWEVENT_FOCUS_GAINED: setActive(true); break;
                case SDL_WINDOWEVENT_FOCUS_LOST: releaseAll(); if (g_settings.pauseUnfocused) setActive(false); break;
                case SDL_WINDOWEVENT_MINIMIZED: if (g_settings.pauseUnfocused) setActive(false); break;
                default: break;
            }
            break;
        case SDL_APP_WILLENTERBACKGROUND: setActive(false); saveSettings(); break;
        case SDL_APP_DIDENTERFOREGROUND: setActive(true); break;
        case SDL_KEYDOWN: {
            if (e.key.repeat) break;
            const SDL_Keycode k = e.key.keysym.sym;
            if (k == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)) { setFullscreen(!g_settings.fullscreen); break; }
#ifdef __APPLE__
            if (k == SDLK_f && (e.key.keysym.mod & KMOD_GUI) && (e.key.keysym.mod & KMOD_CTRL)) { setFullscreen(!g_settings.fullscreen); break; }
            if (k == SDLK_q && (e.key.keysym.mod & KMOD_GUI)) { g_quit = true; break; }
#endif
            const int vk = virtualKey(k);
            if (vk >= VK_F1 && vk <= VK_F12 && !capturing()) hostKey(vk);
            else if (vk) keyDown(vk);
            break;
        }
        case SDL_KEYUP:
            if (const int vk = virtualKey(e.key.keysym.sym)) keyUp(vk);
            break;
        case SDL_CONTROLLERDEVICEADDED: openPad(e.cdevice.which); break;
        case SDL_CONTROLLERDEVICEREMOVED: closePad(e.cdevice.which); break;
        case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
            if (e.button.which != SDL_TOUCH_MOUSEID && e.button.button == SDL_BUTTON_LEFT) {
                int ox, oy;
                windowToOutput(e.button.x, e.button.y, ox, oy);
                pointer(e.type == SDL_MOUSEBUTTONDOWN ? 'P' : 'R', ox, oy);
            }
            break;
        case SDL_MOUSEMOTION:
            if (e.motion.which != SDL_TOUCH_MOUSEID && g_pointerDown) {
                int ox, oy;
                windowToOutput(e.motion.x, e.motion.y, ox, oy);
                pointer('D', ox, oy);
            }
            break;
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
            // the touch screen (the Vita's front panel): one finger at a time is the phone's
            if (e.type == SDL_FINGERDOWN && g_fingerDown) break;
            if (e.type != SDL_FINGERDOWN && (!g_fingerDown || e.tfinger.fingerId != g_finger)) break;
            int cw = 0, ch = 0;
            outputSize(cw, ch);
            const int ox = static_cast<int>(e.tfinger.x * cw), oy = static_cast<int>(e.tfinger.y * ch);
            if (e.type == SDL_FINGERDOWN) { g_fingerDown = true; g_finger = e.tfinger.fingerId; pointer('P', ox, oy); }
            else if (e.type == SDL_FINGERMOTION) pointer('D', ox, oy);
            else { g_fingerDown = false; pointer('R', ox, oy); }
            break;
        }
        default: break;
    }
}

int parseInt(const std::string& s) { return std::atoi(s.c_str()); }

} // namespace

int main(int argc, char** argv) {
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#ifdef SDL_HINT_VITA_TOUCH_MOUSE_DEVICE
    SDL_SetHint(SDL_HINT_VITA_TOUCH_MOUSE_DEVICE, "2");  // no mouse emulation from either panel
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    std::string dataArg, jarArg, configArg, logArg;
    defaultBindings(g_settings);
    g_saveDir = userDir();
    bool widthOverride = false, fpsOverride = false, scaleOverride = false, fullscreenOverride = false, windowed = false,
         noFocusPause = false, noOptionsMenu = false;
    Settings cli;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--data") dataArg = value();
        else if (a == "--jar") jarArg = value();
        else if (a == "--config") configArg = value();
        else if (a == "--save-dir") { g_saveDir = value(); mkdir(g_saveDir.c_str(), 0755); }
        else if (a == "--width") { const std::string v = value(); cli.width = v == "auto" ? 0 : std::clamp(parseInt(v), kBaseW, kBaseW * 4); widthOverride = true; }
        else if (a == "--fps") {
            const std::string v = value();
            cli.fps = v == "display" ? -1 : v == "unlimited" ? 0 : v == "native" ? kNativeFps : std::clamp(parseInt(v), 1, 1000);
            fpsOverride = true;
        }
        else if (a == "--scale") { cli.windowScale = std::clamp(parseInt(value()), 1, 8); scaleOverride = true; }
        else if (a == "--fullscreen") fullscreenOverride = true;
        else if (a == "--windowed") windowed = true;
        else if (a == "--no-focus-pause") noFocusPause = true;
        else if (a == "--log") logArg = value();
        else if (a == "--original-menus") noOptionsMenu = true;
        else if (a == "--autoplay") {
            std::vector<std::uint8_t> bytes;
            if (readFile(value(), bytes)) {
                std::stringstream in(std::string(bytes.begin(), bytes.end()));
                long long t;
                std::string op;
                int key;
                while (in >> t >> op >> key) g_autoplay.emplace(t, std::make_pair(op == "+", key));
            }
        }
        else if (a == "--help" || a == "-h") {
            std::printf("%s (desktop port)\n\n"
                        "--jar FILE        use this J2ME JAR\n"
                        "--data DIR        use an extracted data folder instead\n"
                        "--width N|auto    logical width: %s\n"
                        "--fps N|display|unlimited|native\n"
                        "--scale N         window size as a multiple of the original pixels (1-8)\n"
                        "--fullscreen / --windowed\n"
                        "--no-focus-pause  keep running while another window has focus\n"
                        "--config FILE     settings file (default: settings.ini beside the program, else in %s)\n"
                        "--save-dir DIR    where the save record is kept\n"
                        "--log FILE        write the game's log there on exit\n\n"
                        "Press F1 in the game for controls.\n",
                        utf8(kTitle).c_str(), kWidthHelp, userDir().c_str());
            SDL_Quit();
            return 0;
        }
    }
    g_settingsPath = !configArg.empty() ? configArg : exists(exeDir() + "/settings.ini") && !kVita ? exeDir() + "/settings.ini" : g_saveDir + "/settings.ini";
    std::vector<std::uint8_t> settingsBytes;
    const bool hadSettings = readFile(g_settingsPath, settingsBytes) && parseSettings(std::string(settingsBytes.begin(), settingsBytes.end()), g_settings);
    if (widthOverride) g_settings.width = cli.width;
    if (fpsOverride) g_settings.fps = cli.fps;
    if (scaleOverride) g_settings.windowScale = cli.windowScale;
    if (fullscreenOverride) g_settings.fullscreen = true;
    if (windowed) g_settings.fullscreen = false;
    if (noFocusPause) g_settings.pauseUnfocused = false;

    fonts::addSearchDir(exeDir());
    fonts::addSearchDir(g_saveDir);
#ifdef __APPLE__
    fonts::addSearchDir(exeDir() + "/../Resources");
#endif
    if (kVita) fonts::addSearchDir("app0:");

    // The window first (message boxes and the Vita's dialogs need one).
    int startW = g_settings.width == 0 ? kStartWidth : g_settings.width;
    int winW = startW * g_settings.windowScale, winH = kBaseH * g_settings.windowScale;
    SDL_Rect usable;
    if (!kVita && SDL_GetDisplayUsableBounds(0, &usable) == 0)
        while ((winW > usable.w - 40 || winH > usable.h - 80) && winH > kBaseH) { winW -= startW; winH -= kBaseH; }
    Uint32 flags = SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE;
    if (kVita) { winW = 960; winH = 544; flags = SDL_WINDOW_FULLSCREEN; }
    g_window = SDL_CreateWindow(utf8(kTitle).c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH, flags);
    if (!g_window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(g_window, kBaseW / 2, kBaseH / 2);
    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g_renderer) g_renderer = SDL_CreateRenderer(g_window, -1, 0);
    if (!g_renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    SDL_RenderPresent(g_renderer);

    if (!locateData(dataArg, jarArg)) {
        SDL_Quit();
        return 1;
    }
    if (!hadSettings) saveSettings();
    logLine(fonts::describe());

    int cw = 0, ch = 0;
    outputSize(cw, ch);
    g_logicalWidth = widthForArea(cw, ch);
    gameapi::Options options = gameOptions();
    options.optionsMenu = !noOptionsMenu;
    gameapi::configure(options);
    g_music.open();
    gameapi::start(static_cast<std::int64_t>(SDL_GetPerformanceCounter() ^ (static_cast<Uint64>(SDL_GetTicks()) << 20)), false);
    g_started = true;
    if (g_settings.fullscreen) setFullscreen(true);
    for (int i = 0; i < SDL_NumJoysticks(); ++i) openPad(i);
    if (!hadSettings) helpOverlay();

    double kTick = gameapi::tickSeconds();
    double last = now(), accumulator = 0, fpsWindowStart = last, lastFrame = 0;
    int fpsFrames = 0;
    bool freshTick = true;
    while (!g_quit && !gameapi::finished()) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) handleEvent(e);
        if (g_quit) break;
        pollGamepad();
        const double t = now();
        double dt = std::min(t - last, 0.25);  // window drags, breakpoints, suspend
        last = t;
        if (g_active) accumulator += dt;
        int ran = 0;
        while (accumulator >= kTick && ran < 3) {
            auto scripted = g_autoplay.equal_range(g_tickCount);
            for (auto it = scripted.first; it != scripted.second; ++it) {
                if (it->second.first) gameapi::keyPressed(it->second.second);
                else gameapi::keyReleased(it->second.second);
            }
            ++g_tickCount;
            gameapi::tick();
            afterTick();
            accumulator -= kTick;
            kTick = gameapi::tickSeconds();
            ++ran;
            freshTick = true;
        }
        if (ran == 3) accumulator = 0;

        // Presentation: vsync paces the display rate; other caps skip refreshes; native shows each
        // tick as it is produced.
        const bool interpolate = g_settings.interpolation && g_settings.fps != kNativeFps && g_active;
        bool draw = freshTick;
        if (interpolate) draw = gameapi::renderInterpolated(std::clamp(accumulator / kTick, 0.0, 1.0)) || freshTick;
        const int cap = g_settings.fps < 0 ? 0 : g_settings.fps == kNativeFps ? 0 : g_settings.fps;
        if (cap > 0 && t - lastFrame < 1.0 / cap - 0.002) draw = false;
        if (!overlayText().empty() && t - lastFrame > 0.1) draw = true;  // the overlay fades and counts
        if (draw) {
            present();
            lastFrame = t;
            freshTick = false;
            ++fpsFrames;
        } else {
            const double untilTick = g_active ? kTick - accumulator : 0.05;
            const double wait = std::min(untilTick, interpolate ? 0.002 : 0.05);
            if (wait > 0.001) SDL_Delay(static_cast<Uint32>(wait * 1000.0));
        }
        if (t - fpsWindowStart >= 0.5) {
            setFpsShown(fpsFrames / (t - fpsWindowStart));
            fpsFrames = 0;
            fpsWindowStart = t;
        }
    }
    gameapi::shutdown();
    g_music.stop();
    g_music.close();
    saveSettings();
    if (!logArg.empty()) {
        std::string text;
        for (const auto& line : g_log) text += line + "\n";
        writeFile(logArg, text.data(), text.size());
    }
    clearTexts();
    if (g_frameTex) SDL_DestroyTexture(g_frameTex);
    if (g_pad) SDL_GameControllerClose(g_pad);
    SDL_DestroyRenderer(g_renderer);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    return 0;
}
