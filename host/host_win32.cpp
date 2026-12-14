// Windows host for a translated J2ME engine: window, scaling, timing, keyboard and XInput gamepad
// polling, music (host_midi.cpp), save file and JAR loading. Settings, the in-game options pages and
// the input layer are platform-independent (host_core.cpp). The game itself lives in the generated
// sources behind engine_api.h; nothing here knows the game's rules. What differs per game is in its
// engine/game_host.h (identity, screen, frame rate, widths; via host_util.h) and engine/game_input.h
// (the actions, their default bindings and the phone key each sends).
#include "engine_api.h"
#include "host_core.h"
#include "host_midi.h"
#include "host_util.h"
#include "hd3d.h"
#include "win32_d3d11.h"

#include <windows.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace j2mehost;

namespace {

// ---------------------------------------------------------------- paths and text

std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}
std::string narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}
bool readFile(const std::wstring& path, std::vector<std::uint8_t>& out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(size > 0 ? static_cast<std::size_t>(size) : 0);
    std::size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    return got == out.size();
}
bool writeFile(const std::wstring& path, const void* data, std::size_t size) {
    std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    std::size_t put = size ? std::fwrite(data, 1, size, f) : 0;
    bool ok = put == size && std::fflush(f) == 0;
    std::fclose(f);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool isDirectory(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
std::wstring exeDir() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    std::wstring p(buf, n);
    std::size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : p.substr(0, slash);
}
std::wstring userDir() {
    wchar_t* base = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) {
        dir = std::wstring(base) + L"\\" + j2mehost::kUserFolder;
        CoTaskMemFree(base);
    } else {
        dir = exeDir();
    }
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

// ---------------------------------------------------------------- global host state

std::wstring g_settingsPath;
std::wstring g_saveDir;
std::wstring g_dataDir;                                   // directory with extracted files, or empty
std::map<std::string, std::vector<std::uint8_t>> g_jar;   // or the JAR's entries in memory
HWND g_window = nullptr;
bool g_quit = false;
bool g_active = true;
std::vector<std::string> g_log;
std::multimap<long long, std::pair<bool, int>> g_autoplay; // tick -> (press, phone key): scripted input for automated runs
long long g_tickCount = 0;
std::multimap<long long, std::wstring> g_shots; // --shot TICK FILE: the presented picture after that tick (Direct3D only)

double now() {
    static LARGE_INTEGER freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / static_cast<double>(freq.QuadPart);
}

// ---------------------------------------------------------------- music

// MIDI and Nokia ringing tones are converted to events for the sequencer thread (host_midi.cpp),
// which never blocks this thread; WAV plays through PlaySound from memory. The two are independent
// outputs, so each runtime channel (midp.h AudioChannel) remembers which of them it is using:
// starting a sound stops only its own channel (one channel unless the port mixes effects).
struct Music {
    std::unique_ptr<j2mehost::MidiPlayer> midi;
    std::map<std::size_t, std::shared_ptr<const j2mehost::MidiSong>> songs;   // by content hash
    std::vector<std::uint8_t> wave;   // PlaySound reads it while it plays
    double waveEnd = 0;               // when the WAV finishes (PlaySound has no status)
    bool wavePlaying = false;
    int midiChannel = -1, waveChannel = -1; // the channel using each output

    j2mehost::MidiPlayer& player() {
        if (!midi) {
            midi = std::make_unique<j2mehost::MidiPlayer>();
            midi->setVolume(g_settings.mute ? 0 : g_settings.volume);
        }
        return *midi;
    }
    void applyVolume() { player().setVolume(g_settings.mute ? 0 : g_settings.volume); }
    void flushLog() {
        if (midi) for (auto& line : midi->takeLog()) g_log.push_back(line);
    }
    void stopWave() {
        if (wavePlaying) PlaySoundW(nullptr, nullptr, 0);
        wavePlaying = false;
    }
    void stop() {
        if (midi) midi->stop();
        stopWave();
        midiChannel = waveChannel = -1;
    }
    void stop(int channel) {
        if (midiChannel == channel) { if (midi) midi->stop(); midiChannel = -1; }
        if (waveChannel == channel) { stopWave(); waveChannel = -1; }
    }
    bool playing(int channel) {
        if (wavePlaying && now() >= waveEnd) wavePlaying = false;
        return (waveChannel == channel && wavePlaying) || (midiChannel == channel && midi && midi->playing());
    }
    void startWave(const std::vector<std::uint8_t>& data, int level) {
        // Find the format and data chunks; scale 8/16-bit PCM by the music volume and the game's level
        // (0..255; PlaySound cannot change it once it plays).
        std::size_t p = 12, fmt = 0, body = 0, bodySize = 0;
        while (p + 8 <= data.size()) {
            const std::uint32_t size = data[p + 4] | data[p + 5] << 8 | data[p + 6] << 16 | static_cast<std::uint32_t>(data[p + 7]) << 24;
            if (std::memcmp(&data[p], "fmt ", 4) == 0 && size >= 16) fmt = p + 8;
            if (std::memcmp(&data[p], "data", 4) == 0) { body = p + 8; bodySize = std::min<std::size_t>(size, data.size() - body); break; }
            p += 8 + size + (size & 1);
        }
        if (!fmt || !body) { g_log.push_back("music: unreadable WAV"); return; }
        wave = data;
        const unsigned format = data[fmt] | data[fmt + 1] << 8, bits = data[fmt + 14] | data[fmt + 15] << 8;
        const std::uint32_t rate = data[fmt + 8] | data[fmt + 9] << 8 | data[fmt + 10] << 16 | static_cast<std::uint32_t>(data[fmt + 11]) << 24;
        const double gain = g_settings.mute ? 0.0 : g_settings.volume / 100.0 * level / 255.0;
        if (format == 1 && bits == 16) {
            for (std::size_t i = body; i + 1 < body + bodySize; i += 2) {
                int v = static_cast<std::int16_t>(wave[i] | wave[i + 1] << 8);
                v = static_cast<int>(std::lround(v * gain));
                wave[i] = static_cast<std::uint8_t>(v & 0xff);
                wave[i + 1] = static_cast<std::uint8_t>((v >> 8) & 0xff);
            }
        } else if (format == 1 && bits == 8) {
            for (std::size_t i = body; i < body + bodySize; ++i) wave[i] = static_cast<std::uint8_t>(128 + std::lround((wave[i] - 128) * gain));
        }
        waveEnd = now() + (rate ? static_cast<double>(bodySize) / rate : 0.0);
        wavePlaying = PlaySoundW(reinterpret_cast<LPCWSTR>(wave.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT) != FALSE;
    }
    void start(const std::vector<std::uint8_t>& data, int kind, int loops, int gain, int channel, double startMs) {
        stop(channel);
        if (data.size() >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0 && std::memcmp(data.data() + 8, "WAVE", 4) == 0) {
            if (waveChannel >= 0) stop(waveChannel); // PlaySound plays one WAV
            startWave(data, gain);
            waveChannel = channel;
            return;
        }
        if (midiChannel >= 0) stop(midiChannel); // one song at a time
        const std::size_t key = std::hash<std::string_view>()(std::string_view(reinterpret_cast<const char*>(data.data()), data.size()));
        auto it = songs.find(key);
        if (it == songs.end()) {
            auto song = std::make_shared<j2mehost::MidiSong>();
            std::string error;
            const bool ok = kind == 2 ? j2mehost::parseNokiaTone(data, *song, error) : j2mehost::parseMidi(data, *song, error);
            if (!ok) {
                g_log.push_back("music: " + error);
                return;
            }
            char line[160];
            std::snprintf(line, sizeof line, "music: track of %.1f s, %zu events",
                          song->lengthMs / 1000.0, song->events.size());
            g_log.push_back(line);
            it = songs.emplace(key, std::move(song)).first;
        }
        player().play(it->second, loops, startMs, gain);
        midiChannel = channel;
        flushLog();
    }
} g_music;

// Windows runs the window being moved or resized, a held title-bar button and the window menu in
// loops of its own, inside DefWindowProc: the game stands still there, so the sequencer must too (a
// game may play one sound out of a file of many and stop it by its own clock).
int g_modalDepth = 0;
bool g_resync = false;   // the main loop drops the time spent there
void enterModal() {
    if (++g_modalDepth == 1 && g_music.midi) g_music.midi->setPaused(true);
}
void leaveModal() {
    if (g_modalDepth == 0 || --g_modalDepth > 0) return;
    if (g_music.midi) g_music.midi->setPaused(false);
    g_resync = true;
}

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
    return readFile(g_dataDir + L"\\" + widen(name), out);
}
void hostLog(const std::string& line) {
    if (g_log.size() < 2000) g_log.push_back(line);
    OutputDebugStringA(("[j2me] " + line + "\n").c_str());
}
bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out) { return readFile(g_saveDir + L"\\" + widen(name), out); }
bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data) {
    return writeFile(g_saveDir + L"\\" + widen(name), data.data(), data.size());
}
void hostAudioStart(const std::vector<std::uint8_t>& data, int kind, int loops, int gain, int channel, std::int64_t startUs) {
    g_music.start(data, kind, loops, gain, channel, static_cast<double>(startUs) / 1000.0);
}
bool hostDeleteSave(const std::string& name) { return DeleteFileW((g_saveDir + L"\\" + widen(name)).c_str()) != 0; }
// The record stores in the save folder: the files the runtime wrote (they start with "PRMS"), not
// settings.ini or the data folder.
std::vector<std::string> hostListSaves() {
    std::vector<std::string> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_saveDir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::vector<std::uint8_t> bytes;
        if (readFile(g_saveDir + L"\\" + fd.cFileName, bytes) && bytes.size() >= 4 && std::memcmp(bytes.data(), "PRMS", 4) == 0)
            out.push_back(narrow(fd.cFileName));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}
std::string hostAppProperty(const std::string& key) {
    const char* v = j2mehost::appProperty(key);  // the game's manifest (game_host.h)
    return v ? v : "";
}
std::string hostSystemProperty(const std::string& key) {
    if (key == "microedition.platform") return j2mehost::kPlatform;
    if (key == "microedition.configuration") return "CLDC-1.0";
    if (key == "microedition.profiles") return "MIDP-2.0";
    if (key == "microedition.locale") return "en";
    return "";
}
void hostAudioGain(int gain, int channel) { if (g_music.midi && g_music.midiChannel == channel) g_music.midi->setGain(gain); }
void hostAudioStop(int channel) { g_music.stop(channel); }
bool hostAudioPlaying(int channel) { return g_music.playing(channel); }
}

namespace {
void setFullscreen(bool on);
int displayRefresh();
} // namespace

// ---------------------------------------------------------------- platform hooks (host_core.h)

namespace j2mehost::platform {
double now() { return ::now(); }
int displayRefresh() { return ::displayRefresh(); }
void gameArea(int& width, int& height) {
    RECT rc = {};
    if (g_window) GetClientRect(g_window, &rc);
    width = rc.right;
    height = rc.bottom;
}
void setFullscreen(bool on) { ::setFullscreen(on); }
void applyOrientation() {}
void applyVolume() { g_music.applyVolume(); }
bool writeSettings(const std::string& text) { return writeFile(g_settingsPath, text.data(), text.size()); }
void touchEditLayout() {}
void touchLayoutChanged() {}
} // namespace j2mehost::platform

namespace {

// ---------------------------------------------------------------- game data

bool dataDirValid(const std::wstring& dir) {
    for (const auto& f : j2mehost::requiredDataFiles()) if (!exists(dir + L"\\" + widen(f))) return false;
    return true;
}

// Loads a JAR into memory. Returns an empty string on success, otherwise a message for the user.
std::string loadJar(const std::wstring& path, bool interactive) {
    std::vector<std::uint8_t> bytes;
    if (!readFile(path, bytes)) return "The file could not be read.";
    std::vector<j2mehost::ZipEntry> entries;
    std::string error;
    if (!j2mehost::readZip(bytes, entries, error)) return "This is not a readable JAR (" + error + ").";
    std::map<std::string, std::vector<std::uint8_t>> files;
    for (auto& e : entries) {
        if (e.name.size() > 6 && e.name.compare(e.name.size() - 6, 6, ".class") == 0) continue;
        files[e.name] = std::move(e.data);
    }
    for (const auto& f : j2mehost::requiredDataFiles())
        if (!files.count(f)) return std::string("This JAR is not ") + j2mehost::kExpectedJarName + ": it has no '" + f + "' resource.";
    const std::string hash = j2mehost::sha256Hex(bytes);
    if (hash != j2mehost::kExpectedJarSha256) {
        if (!interactive) return "";
        std::wstring msg = L"This JAR is not the verified build:\n" + widen(j2mehost::kExpectedJarName) + L"\n\nSHA-256: " + widen(hash)
            + L"\n\nIt has the expected resource layout, so it may still work, but it has not been tested.\nUse it anyway?";
        if (MessageBoxW(nullptr, msg.c_str(), kTitle, MB_YESNO | MB_ICONWARNING) != IDYES) return "Import cancelled.";
    }
    g_jar.swap(files);
    g_dataDir.clear();
    return "";
}

bool pickJar(std::wstring& path) {
    wchar_t file[MAX_PATH * 2] = L"";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"J2ME game (*.jar)\0*.jar\0All files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = static_cast<DWORD>(std::size(file));
    const std::wstring dialogTitle = std::wstring(L"Select your ") + kTitle + L" JAR";
    ofn.lpstrTitle = dialogTitle.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    path = file;
    return true;
}

bool locateData(const std::wstring& explicitData, const std::wstring& explicitJar) {
    if (!explicitData.empty()) {
        if (isDirectory(explicitData) && dataDirValid(explicitData)) { g_dataDir = explicitData; return true; }
        if (!isDirectory(explicitData) && loadJar(explicitData, true).empty()) return true;
        MessageBoxW(nullptr, (L"No game data in:\n" + explicitData).c_str(), kTitle, MB_ICONERROR);
        return false;
    }
    if (!explicitJar.empty()) {
        std::string err = loadJar(explicitJar, true);
        if (err.empty()) { g_settings.jar = narrow(explicitJar); return true; }
        MessageBoxW(nullptr, widen(err).c_str(), kTitle, MB_ICONERROR);
        return false;
    }
    const std::wstring exe = exeDir();
    // 1. a JAR beside the executable, 2. the JAR chosen last time, 3. an extracted data folder (developer layouts)
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((exe + L"\\*.jar").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (loadJar(exe + L"\\" + fd.cFileName, false).empty() && !g_jar.empty()) { FindClose(h); return true; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!g_settings.jar.empty() && exists(widen(g_settings.jar)) && loadJar(widen(g_settings.jar), false).empty() && !g_jar.empty()) return true;
    std::vector<std::wstring> dirs = {exe + L"\\data", g_saveDir + L"\\data"};
    std::wstring up = exe;
    for (int i = 0; i < 6; ++i) {
        dirs.push_back(up + L"\\\\" + j2mehost::kDevDataDir);
        std::size_t slash = up.find_last_of(L"\\/");
        if (slash == std::wstring::npos) break;
        up = up.substr(0, slash);
    }
    for (const auto& d : dirs) if (isDirectory(d) && dataDirValid(d)) { g_dataDir = d; return true; }
    int choice = MessageBoxW(nullptr,
        (std::wstring(kTitle) + L" needs the original game's data, which is not included.\n\nSelect your own copy of:\n"
         + widen(j2mehost::kExpectedJarName) + L"\n\nYou can also simply place the JAR next to this program.").c_str(),
        kTitle, MB_OKCANCEL | MB_ICONINFORMATION);
    while (choice == IDOK) {
        std::wstring path;
        if (!pickJar(path)) return false;
        std::string err = loadJar(path, true);
        if (err.empty()) { g_settings.jar = narrow(path); saveSettings(); return true; }
        choice = MessageBoxW(nullptr, (widen(err) + L"\n\nChoose another file?").c_str(), kTitle, MB_OKCANCEL | MB_ICONWARNING);
    }
    return false;
}

// ---------------------------------------------------------------- gamepad (XInput)

struct XInputState { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
typedef DWORD(WINAPI* XInputGetStateFn)(DWORD, XInputState*);
XInputGetStateFn g_xinput = nullptr;
bool g_padConnected = false;
double g_padRetry = 0;

void loadXInput() {
    for (const wchar_t* dll : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
        if (HMODULE m = LoadLibraryW(dll)) {
            g_xinput = reinterpret_cast<XInputGetStateFn>(GetProcAddress(m, "XInputGetState"));
            if (g_xinput) return;
        }
    }
}

void pollGamepad() {
    if (!g_xinput) return;
    if (!g_padConnected && now() < g_padRetry) return; // probing empty slots is slow; retry once a second
    XInputState st = {};
    bool found = false;
    for (DWORD i = 0; i < 4 && !found; ++i) found = g_xinput(i, &st) == ERROR_SUCCESS;
    if (!found) {
        if (g_padConnected) padDisconnected();
        g_padConnected = false;
        g_padRetry = now() + 1.0;
        return;
    }
    if (!g_padConnected) overlay("Gamepad connected");
    g_padConnected = true;
    PadState pad;
    pad.buttons = st.buttons;  // XInput's masks are host_keys.h's PadButton
    if (st.lt > 60) pad.buttons |= PadLT;
    if (st.rt > 60) pad.buttons |= PadRT;
    pad.lx = static_cast<float>(st.lx / 32767.0);
    pad.ly = static_cast<float>(st.ly / 32767.0);
    padUpdate(pad);
}

// ---------------------------------------------------------------- window and presentation

const int kFpsPresets[] = {-1, kNativeFps, 30, 60, 120, 144, 240, 0};
WINDOWPLACEMENT g_placement = {sizeof(WINDOWPLACEMENT)};
HDC g_backDc = nullptr;
HBITMAP g_backBitmap = nullptr;
int g_backW = 0, g_backH = 0;
// Where present() put the picture (client pixels) and its size in screen pixels: the mouse is the
// touch screen of a touch game (GAME_POINTER).
int g_picX = 0, g_picY = 0, g_picW = 0, g_picH = 0, g_frameW = 0, g_frameH = 0;
bool g_mouseDown = false;

int displayRefresh() {
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) return static_cast<int>(dm.dmDisplayFrequency);
    return 60;
}

void setFullscreen(bool on) {
    DWORD style = static_cast<DWORD>(GetWindowLongPtrW(g_window, GWL_STYLE));
    if (on) {
        MONITORINFO mi = {sizeof(mi)};
        if (GetWindowPlacement(g_window, &g_placement) && GetMonitorInfoW(MonitorFromWindow(g_window, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongPtrW(g_window, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(g_window, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLongPtrW(g_window, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_window, &g_placement);
        SetWindowPos(g_window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    g_settings.fullscreen = on;
    if (!GAME_POINTER) ShowCursor(on ? FALSE : TRUE); // a touch game keeps the mouse pointer
}

void present(HDC dc) {
    RECT rc;
    GetClientRect(g_window, &rc);
    const int cw = rc.right, ch = rc.bottom;
    if (cw <= 0 || ch <= 0) return;
    if (!g_backDc || cw != g_backW || ch != g_backH) {
        if (g_backBitmap) DeleteObject(g_backBitmap);
        if (g_backDc) DeleteDC(g_backDc);
        g_backDc = CreateCompatibleDC(dc);
        g_backBitmap = CreateCompatibleBitmap(dc, cw, ch);
        SelectObject(g_backDc, g_backBitmap);
        g_backW = cw;
        g_backH = ch;
    }
    gameapi::Frame f = gameapi::frame();
    if (f.pixels && f.width > 0) {
        double scale = std::min(static_cast<double>(cw) / f.width, static_cast<double>(ch) / f.height);
        if (g_settings.integerScale && scale >= 1.0) scale = std::floor(scale);
        const int dw = std::max(1, static_cast<int>(f.width * scale + 0.5)), dh = std::max(1, static_cast<int>(f.height * scale + 0.5));
        g_picX = (cw - dw) / 2, g_picY = (ch - dh) / 2, g_picW = dw, g_picH = dh, g_frameW = f.width, g_frameH = f.height;
    }
    if (d3d::ready()) {
        d3d::Picture picture;
        if (f.pixels && f.width > 0) picture = {g_picX, g_picY, g_picW, g_picH};
        d3d::PresentOptions options;
        options.smooth = g_settings.smooth;
        options.resolution3d = g_settings.resolution3d;
        options.antialias = g_settings.antialias;
        if (d3d::present(f, picture, options, widen(overlayText()))) return;
        j2me::hd3d::setEnabled(false);
        overlay("Direct3D stopped working: the picture is drawn with GDI now (the 3D at the original resolution)");
    }
    PatBlt(g_backDc, 0, 0, cw, ch, BLACKNESS);
    if (f.pixels && f.width > 0) {
        const int dx = g_picX, dy = g_picY, dw = g_picW, dh = g_picH;
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = f.width;
        bi.bmiHeader.biHeight = -f.height;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(g_backDc, g_settings.smooth ? HALFTONE : COLORONCOLOR);
        if (g_settings.smooth) SetBrushOrgEx(g_backDc, 0, 0, nullptr);
        StretchDIBits(g_backDc, dx, dy, dw, dh, 0, 0, f.width, f.height, f.pixels, &bi, DIB_RGB_COLORS, SRCCOPY);
    }
    const std::string text = overlayText();
    if (!text.empty()) {
        std::wstring w = widen(text);
        SetBkMode(g_backDc, OPAQUE);
        SetBkColor(g_backDc, RGB(0, 0, 0));
        SetTextColor(g_backDc, RGB(255, 220, 120));
        RECT tr = {8, 8, cw - 8, ch - 8};
        DrawTextW(g_backDc, w.c_str(), static_cast<int>(w.size()), &tr, DT_LEFT | DT_TOP | DT_NOPREFIX | DT_WORDBREAK);
    }
    BitBlt(dc, 0, 0, cw, ch, g_backDc, 0, 0, SRCCOPY);
}

void helpOverlay() {
    overlay("Settings are in the game: PC OPTIONS in the main menu and the pause menu (display, audio, keyboard, gamepad, controls).\n"
            + std::string(kControlsHelp) +
            "Shortcuts: F1 help  F8 width  F9 frame rate  F10 smooth motion  F11 fullscreen  F6 mute  F3 fps", 8.0);
}

void hostKey(int vk) {
    switch (vk) {
        case VK_F1: helpOverlay(); break;
        case VK_F3: g_settings.showFps = !g_settings.showFps; break;
        case VK_F5: overlay(saveSettings() ? "Settings saved" : "Could not save settings"); break;
        case VK_F6:
            g_settings.mute = !g_settings.mute;
            g_music.applyVolume();
            overlay(g_settings.mute ? "Music muted" : "Music on");
            break;
        case VK_F8: {
            int i = 0;
            for (int k = 0; k < static_cast<int>(std::size(kWidthChoices)); ++k) if (kWidthChoices[k] == g_settings.width) i = k;
            g_settings.width = kWidthChoices[(i + 1) % std::size(kWidthChoices)];
            applyLogicalWidth();
            overlay(g_settings.width == 0 ? "Width: auto (" + std::to_string(g_logicalWidth) + ", follows the window)"
                                          : "Width: " + std::to_string(g_settings.width) + (g_settings.width == kBaseW ? " (original)" : ""));
            break;
        }
        case VK_F9: {
            int i = 0;
            for (int k = 0; k < static_cast<int>(std::size(kFpsPresets)); ++k) if (kFpsPresets[k] == g_settings.fps) i = k;
            g_settings.fps = kFpsPresets[(i + 1) % std::size(kFpsPresets)];
            overlay("Frame rate: " + describeFps());
            break;
        }
        case VK_F10:
            g_settings.interpolation = !g_settings.interpolation;
            reconfigure();
            overlay(g_settings.interpolation ? "Interpolation on" : "Interpolation off (original motion)");
            break;
        case VK_F11: setFullscreen(!g_settings.fullscreen); break;
        default: break;
    }
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE: g_quit = true; return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            present(dc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            if (g_window) applyLogicalWidth();
            return 0;
        case WM_ACTIVATE: {
            const bool active = !g_settings.pauseUnfocused || (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp));
            if (LOWORD(wp) == WA_INACTIVE) releaseAll();
            if (active != g_active) {
                g_active = active;
                releaseAll();
                if (active) gameapi::showNotify();
                else gameapi::hideNotify();
            }
            return 0;
        }
        case WM_NCLBUTTONDOWN: {
            enterModal();
            const LRESULT r = DefWindowProcW(hwnd, msg, wp, lp);
            leaveModal();
            return r;
        }
        case WM_ENTERSIZEMOVE: case WM_ENTERMENULOOP: enterModal(); return 0;
        case WM_EXITSIZEMOVE: case WM_EXITMENULOOP: leaveModal(); return 0;
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN && (lp & (1 << 29))) { setFullscreen(!g_settings.fullscreen); return 0; }
            if (wp == VK_F10) { hostKey(VK_F10); return 0; }
            break;
        case WM_KEYDOWN:
            if (gameapi::textEntryActive() && !(wp >= VK_F1 && wp <= VK_F12)) {
                // a Form asking for text: Backspace clears (repeats too), Enter selects, Esc the other
                // command; other keys arrive as WM_CHAR
                const int code = wp == VK_BACK ? -8 : wp == VK_RETURN ? -5 : wp == VK_ESCAPE ? -7 : 0;
                if (code != 0) { gameapi::keyPressed(code); gameapi::keyReleased(code); }
                return 0;
            }
            if (lp & (1 << 30)) return 0; // auto-repeat
            if (wp >= VK_F1 && wp <= VK_F12) hostKey(static_cast<int>(wp));
            else keyDown(static_cast<int>(wp));
            return 0;
        case WM_KEYUP:
            keyUp(static_cast<int>(wp));
            return 0;
        case WM_CHAR:
            // typed text for a Form (gameapi::textEntryActive), as the character's key code
            if (gameapi::textEntryActive() && wp >= 32 && wp <= 126) {
                gameapi::keyPressed(static_cast<int>(wp));
                gameapi::keyReleased(static_cast<int>(wp));
            }
            return 0;
#if GAME_POINTER
        case WM_LBUTTONDOWN: case WM_MOUSEMOVE: case WM_LBUTTONUP: {
            // the mouse as the phone's touch screen, in the game's screen pixels
            if (g_picW <= 0 || g_picH <= 0) return 0;
            const int mx = static_cast<short>(LOWORD(lp)), my = static_cast<short>(HIWORD(lp));
            const bool inside = mx >= g_picX && my >= g_picY && mx < g_picX + g_picW && my < g_picY + g_picH;
            const int x = std::clamp((mx - g_picX) * g_frameW / g_picW, 0, g_frameW - 1);
            const int y = std::clamp((my - g_picY) * g_frameH / g_picH, 0, g_frameH - 1);
            if (msg == WM_LBUTTONDOWN && inside && !g_mouseDown) {
                g_mouseDown = true;
                noteInputDevice(InputDevice::Touch);  // GAME'S TOUCH CONTROLS: AUTO shows the game's own again
                SetCapture(hwnd);
                gameapi::pointerPressed(x, y);
            } else if (msg == WM_MOUSEMOVE && g_mouseDown) {
                gameapi::pointerDragged(x, y);
            } else if (msg == WM_LBUTTONUP && g_mouseDown) {
                g_mouseDown = false;
                ReleaseCapture();
                gameapi::pointerReleased(x, y);
            }
            return 0;
        }
#endif
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize.x = kBaseW + 20;
            mm->ptMinTrackSize.y = kBaseH + 40;
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring dataArg, jarArg, configArg, logArg;
    defaultBindings(g_settings);
    g_saveDir = userDir();
    bool widthOverride = false, fpsOverride = false, scaleOverride = false, fullscreenOverride = false, windowed = false, noFocusPause = false, noOptionsMenu = false;
    Settings cli;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        auto value = [&]() -> std::wstring { return i + 1 < argc ? argv[++i] : L""; };
        if (a == L"--data") dataArg = value();
        else if (a == L"--jar") jarArg = value();
        else if (a == L"--config") configArg = value();
        else if (a == L"--save-dir") { g_saveDir = value(); CreateDirectoryW(g_saveDir.c_str(), nullptr); }
        else if (a == L"--width") { std::wstring v = value(); cli.width = (v == L"auto") ? 0 : std::clamp(_wtoi(v.c_str()), kBaseW, kBaseW * 4); widthOverride = true; }
        else if (a == L"--fps") { std::wstring v = value(); cli.fps = v == L"display" ? -1 : v == L"unlimited" ? 0 : v == L"native" ? kNativeFps : std::clamp(_wtoi(v.c_str()), 1, 1000); fpsOverride = true; }
        else if (a == L"--scale") { cli.windowScale = std::clamp(_wtoi(value().c_str()), 1, 8); scaleOverride = true; }
        else if (a == L"--fullscreen") fullscreenOverride = true;
        else if (a == L"--windowed") windowed = true;
        else if (a == L"--no-focus-pause") noFocusPause = true;
        else if (a == L"--log") logArg = value();
        else if (a == L"--original-menus") noOptionsMenu = true;
        else if (a == L"--shot") { const long long t = _wtoi64(value().c_str()); g_shots.emplace(t, value()); }
        else if (a == L"--autoplay") {
            // "<tick> <+|-> <phone key code>" lines, the same format the checker uses
            std::vector<std::uint8_t> bytes;
            if (readFile(value(), bytes)) {
                std::stringstream in(std::string(bytes.begin(), bytes.end()));
                long long t; std::string op; int key;
                while (in >> t >> op >> key) g_autoplay.emplace(t, std::make_pair(op == "+", key));
            }
        }
        else if (a == L"--help" || a == L"-h" || a == L"/?") {
            MessageBoxW(nullptr,
                (std::wstring(kTitle) + L" (desktop port)\n\n"
                L"--jar FILE        use this J2ME JAR\n"
                L"--data DIR        use an extracted data folder instead\n"
                L"--width N|auto    logical width: " + j2mehost::kWidthHelpW + L"\n"
                L"--fps N|display|unlimited|native\n"
                L"--scale N         window size as a multiple of the original pixels (1-8)\n"
                L"--fullscreen / --windowed\n"
                L"--no-focus-pause  keep running while another window has focus\n"
                L"--config FILE     settings file (default: settings.ini beside the program, else in %LOCALAPPDATA%)\n"
                L"--save-dir DIR    where the save record is kept\n\nPress F1 in the game for controls.").c_str(),
                kTitle, MB_OK);
            return 0;
        }
    }
    g_settingsPath = !configArg.empty() ? configArg : exists(exeDir() + L"\\settings.ini") ? exeDir() + L"\\settings.ini" : g_saveDir + L"\\settings.ini";
    std::vector<std::uint8_t> settingsBytes;
    const bool hadSettings = readFile(g_settingsPath, settingsBytes) && parseSettings(std::string(settingsBytes.begin(), settingsBytes.end()), g_settings);
    if (widthOverride) g_settings.width = cli.width;
    if (fpsOverride) g_settings.fps = cli.fps;
    if (scaleOverride) g_settings.windowScale = cli.windowScale;
    if (fullscreenOverride) g_settings.fullscreen = true;
    if (windowed) g_settings.fullscreen = false;
    if (noFocusPause) g_settings.pauseUnfocused = false;

    if (!locateData(dataArg, jarArg)) return 1;
    if (!hadSettings) saveSettings();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = j2mehost::kWindowClass;
    RegisterClassExW(&wc);
    const int startW = g_settings.width == 0 ? j2mehost::kStartWidth : g_settings.width;
    RECT rc = {0, 0, startW * g_settings.windowScale, kBaseH * g_settings.windowScale};
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    while ((rc.right > work.right - work.left - 40 || rc.bottom > work.bottom - work.top - 80) && rc.bottom > kBaseH) {
        rc.right -= startW;
        rc.bottom -= kBaseH;
    }
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    g_window = CreateWindowExW(0, wc.lpszClassName, kTitle, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                               rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, instance, nullptr);
    if (!g_window) return 1;

    {
        std::string error;
        if (!d3d::init(g_window, error)) {
            d3d::shutdown();
            g_log.push_back("Direct3D 11: " + error + "; drawing with GDI");
        }
    }

    RECT client;
    GetClientRect(g_window, &client);
    g_logicalWidth = widthForArea(client.right, client.bottom);
    gameapi::Options options = gameOptions();
    options.optionsMenu = !noOptionsMenu;
    gameapi::configure(options);
    LARGE_INTEGER seed;
    QueryPerformanceCounter(&seed);
    gameapi::start(seed.QuadPart ^ static_cast<long long>(GetTickCount64()), false);

    ShowWindow(g_window, show);
    if (g_settings.fullscreen) setFullscreen(true);
    loadXInput();
    timeBeginPeriod(1);
    if (!hadSettings) helpOverlay();

    double kTick = gameapi::tickSeconds(); // Game.run(): the original loop period, re-read after every tick
    double last = now(), accumulator = 0, nextFrame = last, fpsWindowStart = last;
    int fpsFrames = 0;
    bool freshTick = true;
    while (!g_quit && !gameapi::finished()) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_quit = true;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (g_quit) break;
        pollGamepad();
        j2me::hd3d::setEnabled(d3d::ready() && g_settings.resolution3d != 1);
        g_hd3dOffered = d3d::ready() && j2me::hd3d::used();
        const double t = now();
        if (g_resync) { g_resync = false; last = t; }
        double dt = t - last;
        last = t;
        if (dt > 0.25) dt = 0.25; // breakpoints, a slow disk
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

        const bool interpolate = g_settings.interpolation && g_settings.fps != kNativeFps && g_active;
        bool draw = freshTick;
        if (interpolate) draw = gameapi::renderInterpolated(std::clamp(accumulator / kTick, 0.0, 1.0)) || freshTick;
        if (draw) {
            if (freshTick) {
                // --shot: the presented picture, and beside it the screen image the game drew (.screen.ppm)
                auto shots = g_shots.equal_range(g_tickCount);
                for (auto it = shots.first; it != shots.second; ++it) {
                    d3d::requestShot(it->second);
                    const gameapi::Frame f = gameapi::frame();
                    std::string ppm = "P6\n" + std::to_string(f.width) + " " + std::to_string(f.height) + "\n255\n";
                    for (int i = 0; i < f.width * f.height; ++i) {
                        ppm.push_back(static_cast<char>(f.pixels[i] >> 16));
                        ppm.push_back(static_cast<char>(f.pixels[i] >> 8));
                        ppm.push_back(static_cast<char>(f.pixels[i]));
                    }
                    writeFile(it->second + L".screen.ppm", ppm.data(), ppm.size());
                }
                g_shots.erase(shots.first, shots.second);
            }
            HDC dc = GetDC(g_window);
            present(dc);
            ReleaseDC(g_window, dc);
            freshTick = false;
            ++fpsFrames;
        }
        if (t - fpsWindowStart >= 0.5) {
            setFpsShown(fpsFrames / (t - fpsWindowStart));
            fpsFrames = 0;
            fpsWindowStart = t;
        }
        // Pace presentation. Without interpolation there is nothing new to show between ticks.
        // Native shows each tick as it is produced (20 fps, 15 during cutscenes), so it needs no cap of its own.
        int cap = g_settings.fps < 0 ? displayRefresh() : g_settings.fps == kNativeFps ? 0 : g_settings.fps;
        double frameTime = cap > 0 ? 1.0 / cap : 0.0;
        if (!interpolate) frameTime = std::max(frameTime, 0.004);
        nextFrame += frameTime;
        double current = now();
        if (nextFrame < current - 0.1) nextFrame = current;
        double untilTick = kTick - accumulator;
        double wait = std::min(nextFrame - current, g_active ? untilTick : 0.05);
        if (!g_active) wait = 0.05;
        if (wait > 0.002) Sleep(static_cast<DWORD>((wait - 0.001) * 1000.0));
        else if (cap == 0 && interpolate) Sleep(0);
        while (cap > 0 && g_active && now() < std::min(nextFrame, last + untilTick)) YieldProcessor();
    }
    timeEndPeriod(1);
    j2me::hd3d::setEnabled(false);
    d3d::shutdown();
    gameapi::shutdown();
    g_music.stop();
    g_music.flushLog();
    g_music.midi.reset();
    saveSettings();
    if (!logArg.empty()) {
        std::string text;
        for (const auto& line : g_log) text += line + "\n";
        writeFile(logArg, text.data(), text.size());
    }
    DestroyWindow(g_window);
    return 0;
}
