// Android host for a translated J2ME engine: a NativeActivity (android_native_app_glue) with an
// OpenGL ES 2 picture, the touch controls (touch_controls.cpp), gamepads and keyboards, music through
// MediaPlayer, the save records in the app's files directory, and the user's JAR picked with the
// system file picker. Settings, the in-game options pages and the input layer are host_core.cpp's,
// the same as on Windows. The Java side is kit/android/java/org/j2mekit/host/J2meActivity.java
// (fonts, sound, dialogs, the file picker, orientation, haptics), reached through JNI.
#include "engine_api.h"
#include "host_core.h"
#include "host_midi.h"
#include "host_util.h"
#include "touch_controls.h"

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/asset_manager.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <dirent.h>
#include <jni.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <pthread.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace j2mehost;

namespace {

// ---------------------------------------------------------------- files

android_app* g_app = nullptr;
std::string g_filesDir, g_cacheDir, g_saveDir, g_settingsPath, g_jarPath;
std::map<std::string, std::vector<std::uint8_t>> g_jar;
std::vector<std::string> g_log;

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
    ok = ok && fsync(fileno(f)) == 0;
    std::fclose(f);
    if (!ok) { std::remove(tmp.c_str()); return false; }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
bool exists(const std::string& path) { struct stat st; return stat(path.c_str(), &st) == 0; }

double now() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// ---------------------------------------------------------------- JNI

JavaVM* g_vm = nullptr;
jobject g_activity = nullptr;   // global ref
jclass g_activityClass = nullptr;
pthread_key_t g_envKey;

void detachThread(void*) { if (g_vm) g_vm->DetachCurrentThread(); }

// The game runs on fiber threads (fiber.cpp), so any thread may call into Java: attach on first use.
JNIEnv* env() {
    JNIEnv* e = nullptr;
    if (g_vm->GetEnv(reinterpret_cast<void**>(&e), JNI_VERSION_1_6) == JNI_OK) return e;
    g_vm->AttachCurrentThread(&e, nullptr);
    pthread_setspecific(g_envKey, e);
    return e;
}
jmethodID method(const char* name, const char* sig) {
    static std::mutex lock;
    static std::unordered_map<std::string, jmethodID> cache;
    std::lock_guard<std::mutex> l(lock);
    const std::string key = std::string(name) + sig;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    jmethodID id = env()->GetMethodID(g_activityClass, name, sig);
    cache[key] = id;
    return id;
}
void clearException(JNIEnv* e) {
    if (e->ExceptionCheck()) { e->ExceptionDescribe(); e->ExceptionClear(); }
}
jstring jstr(JNIEnv* e, const std::string& s) { return e->NewStringUTF(s.c_str()); }
void callVoid(const char* name, const char* sig, ...) {
    JNIEnv* e = env();
    va_list args;
    va_start(args, sig);
    e->CallVoidMethodV(g_activity, method(name, sig), args);
    va_end(args);
    clearException(e);
}
int callInt(const char* name, const char* sig, ...) {
    JNIEnv* e = env();
    va_list args;
    va_start(args, sig);
    const jint v = e->CallIntMethodV(g_activity, method(name, sig), args);
    va_end(args);
    clearException(e);
    return v;
}
// An int[] result as a vector (empty when null).
std::vector<int> callInts(const char* name, const char* sig, ...) {
    JNIEnv* e = env();
    va_list args;
    va_start(args, sig);
    jintArray a = static_cast<jintArray>(e->CallObjectMethodV(g_activity, method(name, sig), args));
    va_end(args);
    clearException(e);
    std::vector<int> out;
    if (!a) return out;
    const jsize n = e->GetArrayLength(a);
    out.resize(static_cast<std::size_t>(n));
    if (n) e->GetIntArrayRegion(a, 0, n, out.data());
    e->DeleteLocalRef(a);
    return out;
}

void logLine(const std::string& line) {
    __android_log_print(ANDROID_LOG_INFO, "j2me", "%s", line.c_str());
    if (g_log.size() < 2000) g_log.push_back(line);
}

// ---------------------------------------------------------------- sound

int g_soundSerial = 0;
bool g_soundPlaying = false;
int g_soundChannel = 0;      // the runtime channel (midp.h AudioChannel) that started the sound
double g_soundCheck = 0;
int g_soundGain = 255;       // the game's level for the sound, 0..255

float volumeGain() { return g_settings.mute ? 0.0f : g_settings.volume / 100.0f * static_cast<float>(g_soundGain) / 255.0f; }

void soundStart(const std::vector<std::uint8_t>& data, int kind, int loops, double startMs) {
    std::vector<std::uint8_t> file;
    std::string ext = ".mid";
    if (data.size() >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0 && std::memcmp(data.data() + 8, "WAVE", 4) == 0) {
        file = data;
        ext = ".wav";
    } else if (kind == 2) {
        MidiSong song;
        std::string error;
        if (!parseNokiaTone(data, song, error)) { logLine("music: " + error); return; }
        file = writeMidiFile(song);
    } else if (startMs > 0) {
        // MediaPlayer seeks MIDI only roughly, so it gets the rest of the song as a file of its own,
        // beginning with the channel state there (a looping one repeats that part, not all of it)
        MidiSong song, rest;
        std::string error;
        if (!parseMidi(data, song, error)) { logLine("music: " + error); return; }
        std::vector<std::uint32_t> setup;
        const std::size_t first = seekMidi(song, startMs, setup);
        for (std::uint32_t msg : setup) rest.events.push_back({0, msg});
        for (std::size_t i = first; i < song.events.size(); ++i) rest.events.push_back({std::max(song.events[i].ms - startMs, 0.0), song.events[i].msg});
        rest.lengthMs = std::max(song.lengthMs - startMs, 0.0);
        file = writeMidiFile(rest);
    } else {
        file = data;  // a Standard MIDI File already
    }
    // a new name each time: MediaPlayer may still hold the previous file open
    const std::string path = g_cacheDir + "/sound" + std::to_string(g_soundSerial++ % 4) + ext;
    if (!writeFile(path, file.data(), file.size())) { logLine("music: cannot write " + path); return; }
    JNIEnv* e = env();
    jstring p = jstr(e, path);
    callVoid("playSound", "(Ljava/lang/String;IF)V", p, loops, volumeGain());
    e->DeleteLocalRef(p);
    g_soundPlaying = true;
    g_soundCheck = now() + 0.05;
}

} // namespace

// ---------------------------------------------------------------- engine host hooks

namespace j2me {
bool hostReadResource(const std::string& name, std::vector<std::uint8_t>& out) {
    auto it = g_jar.find(name);
    if (it == g_jar.end()) return false;
    out = it->second;
    return true;
}
void hostLog(const std::string& line) { logLine(line); }
bool hostLoadSave(const std::string& name, std::vector<std::uint8_t>& out) { return readFile(g_saveDir + "/" + name, out); }
bool hostStoreSave(const std::string& name, const std::vector<std::uint8_t>& data) {
    return writeFile(g_saveDir + "/" + name, data.data(), data.size());
}
bool hostDeleteSave(const std::string& name) { return std::remove((g_saveDir + "/" + name).c_str()) == 0; }
std::vector<std::string> hostListSaves() {
    std::vector<std::string> out;
    if (DIR* d = opendir(g_saveDir.c_str())) {
        while (dirent* ent = readdir(d)) {
            std::vector<std::uint8_t> bytes;
            const std::string name = ent->d_name;
            if (name == "." || name == "..") continue;
            if (readFile(g_saveDir + "/" + name, bytes) && bytes.size() >= 4 && std::memcmp(bytes.data(), "PRMS", 4) == 0) out.push_back(name);
        }
        closedir(d);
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
// One MediaPlayer: every channel shares it, so a mixed port's effect still replaces its music here.
void hostAudioStart(const std::vector<std::uint8_t>& data, int kind, int loops, int gain, int channel, std::int64_t startUs) {
    g_soundGain = std::clamp(gain, 0, 255);
    soundStart(data, kind, loops, static_cast<double>(startUs) / 1000.0);
    g_soundChannel = channel;
}
void hostAudioGain(int gain, int channel) {
    if (channel != g_soundChannel) return;
    g_soundGain = std::clamp(gain, 0, 255);
    callVoid("setSoundVolume", "(F)V", volumeGain());
}
void hostAudioStop(int channel) {
    if (channel != g_soundChannel) return;
    callVoid("stopSound", "()V");
    g_soundPlaying = false;
}
bool hostAudioPlaying(int channel) {
    if (channel != g_soundChannel) return false;
    // asked every tick: Java is asked at most every 50 ms
    if (g_soundPlaying && now() >= g_soundCheck) {
        g_soundPlaying = callInt("soundPlaying", "()I") != 0;
        g_soundCheck = now() + 0.05;
    }
    return g_soundPlaying;
}

// Fonts: Android's Paint without anti-aliasing, like the phone's bitmap fonts (J2meActivity).
bool hostFontMetrics(const std::string& face, int px, int style, int& height, int& ascent) {
    JNIEnv* e = env();
    jstring f = jstr(e, face);
    std::vector<int> m = callInts("fontMetrics", "(Ljava/lang/String;II)[I", f, px, style);
    e->DeleteLocalRef(f);
    if (m.size() < 2) return false;
    height = m[0];
    ascent = m[1];
    return true;
}
bool hostGlyph(const std::string& face, int px, int style, char16_t c, int height, int& advance, int& width, std::vector<std::uint8_t>& mask) {
    JNIEnv* e = env();
    jstring f = jstr(e, face);
    std::vector<int> g = callInts("glyph", "(Ljava/lang/String;IIII)[I", f, px, style, static_cast<int>(c), height);
    e->DeleteLocalRef(f);
    if (g.size() < 2) return false;
    advance = g[0];
    width = g[1];
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (g.size() < 2 + n) return false;
    mask.resize(n);
    for (std::size_t i = 0; i < n; ++i) mask[i] = g[2 + i] ? 1 : 0;
    return true;
}
} // namespace j2me

namespace {

// ---------------------------------------------------------------- state

EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;
EGLConfig g_config = nullptr;
int g_screenW = 0, g_screenH = 0;
bool g_started = false, g_resumed = false, g_focused = false, g_active = false, g_quit = false;
touch::Controls* g_touch = nullptr;
touch::Rect g_picture;
PadState g_pad;
bool g_padSeen = false;
unsigned g_padKeys = 0;       // buttons from key events
unsigned g_padAxes = 0;       // d-pad and triggers from axes
long long g_tickCount = 0;

bool portrait() { return g_screenH > g_screenW; }

// A touch game (GAME_POINTER): the finger on the picture that is not on a touch control.
int g_gamePointer = -1;
int g_lastGameX = 0, g_lastGameY = 0;
void gamePoint(float x, float y, int& gx, int& gy) {
    gameapi::Frame f = gameapi::frame();
    const int fw = f.width > 0 ? f.width : g_logicalWidth, fh = f.height > 0 ? f.height : kBaseH;
    gx = std::clamp(static_cast<int>((x - g_picture.x) * fw / std::max(1.0f, g_picture.w)), 0, fw - 1);
    gy = std::clamp(static_cast<int>((y - g_picture.y) * fh / std::max(1.0f, g_picture.h)), 0, fh - 1);
}
void gamePointer(char op, int x, int y) {
#if GAME_POINTER
    g_lastGameX = x;
    g_lastGameY = y;
    if (op == 'P') gameapi::pointerPressed(x, y);
    else if (op == 'D') gameapi::pointerDragged(x, y);
    else gameapi::pointerReleased(x, y);
#else
    (void)op, (void)x, (void)y;
#endif
}
bool touchReserves() { return portrait() && g_settings.touchMode != TouchOff; }

void relayout() {
    if (g_screenW <= 0 || g_screenH <= 0) return;
    const touch::Rect area = touchReserves() ? touch::Controls::pictureArea(g_screenW, g_screenH, true, kBaseW, kBaseH)
                                             : touch::Rect{0, 0, static_cast<float>(g_screenW), static_cast<float>(g_screenH)};
    applyLogicalWidth();
    gameapi::Frame f = gameapi::frame();
    const int fw = f.width > 0 ? f.width : g_logicalWidth, fh = f.height > 0 ? f.height : kBaseH;
    double scale = std::min(area.w / fw, area.h / fh);
    if (g_settings.integerScale && scale >= 1.0) scale = std::floor(scale);
    g_picture.w = static_cast<float>(fw * scale);
    g_picture.h = static_cast<float>(fh * scale);
    g_picture.x = area.x + (area.w - g_picture.w) / 2;
    g_picture.y = touchReserves() ? area.y : area.y + (area.h - g_picture.h) / 2;
    if (g_touch) g_touch->layout(g_screenW, g_screenH, portrait(), g_picture);
}

void updateActive() {
    const bool active = g_started && g_resumed && g_surface != EGL_NO_SURFACE && (g_focused || !g_settings.pauseUnfocused);
    if (active == g_active) return;
    g_active = active;
    releaseAll();
    if (g_touch) g_touch->cancelAll();
    if (!g_started) return;
    if (active) gameapi::showNotify();
    else gameapi::hideNotify();
}

} // namespace

// ---------------------------------------------------------------- platform hooks (host_core.h)

namespace j2mehost::platform {
double now() { return ::now(); }
int displayRefresh() {
    static int hz = 0;
    if (hz == 0) hz = std::max(30, callInt("displayRefresh", "()I"));
    return hz;
}
void gameArea(int& width, int& height) {
    const touch::Rect area = touchReserves() ? touch::Controls::pictureArea(g_screenW, g_screenH, true, kBaseW, kBaseH)
                                             : touch::Rect{0, 0, static_cast<float>(g_screenW), static_cast<float>(g_screenH)};
    width = static_cast<int>(area.w);
    height = static_cast<int>(area.h);
}
void setFullscreen(bool) {}
void applyOrientation() { callVoid("setOrientation", "(I)V", g_settings.orientation); }
void applyVolume() { callVoid("setSoundVolume", "(F)V", volumeGain()); }
bool writeSettings(const std::string& text) { return writeFile(g_settingsPath, text.data(), text.size()); }
void touchEditLayout() { if (g_touch) g_touch->startEdit(); }
void touchLayoutChanged() {
    if (g_touch) g_touch->reload();
    relayout();
}
} // namespace j2mehost::platform

namespace {

// ---------------------------------------------------------------- the JAR

// Loads the JAR into memory. Empty on success, otherwise a message for the user.
std::string loadJar(const std::string& path, bool& verified) {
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
    verified = sha256Hex(bytes) == kExpectedJarSha256;
    g_jar.swap(files);
    return "";
}

// Pumps the app's events until a Java dialog or the picker answers (they run on the UI thread).
void pumpEvents();
int waitFor(const char* poll) {
    for (;;) {
        pumpEvents();
        if (g_app->destroyRequested) return -2;
        const int v = callInt(poll, "()I");
        if (v >= 0) return v;
        usleep(20000);
    }
}

bool ask(const std::string& message, const std::string& yes, const std::string& no) {
    JNIEnv* e = env();
    jstring t = jstr(e, utf8(kTitle)), m = jstr(e, message), y = jstr(e, yes), n = jstr(e, no);
    callVoid("ask", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", t, m, y, n);
    e->DeleteLocalRef(t); e->DeleteLocalRef(m); e->DeleteLocalRef(y); e->DeleteLocalRef(n);
    return waitFor("askResult") == 1;
}

// A JAR the APK carries (assets/game.jar, a personal build: j2pk android --with-jar) is copied once.
void copyBundledJar() {
    if (exists(g_jarPath) || !g_app->activity->assetManager) return;
    AAsset* a = AAssetManager_open(g_app->activity->assetManager, "game.jar", AASSET_MODE_STREAMING);
    if (!a) return;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(AAsset_getLength(a)));
    const int got = bytes.empty() ? 0 : AAsset_read(a, bytes.data(), bytes.size());
    AAsset_close(a);
    if (got == static_cast<int>(bytes.size())) writeFile(g_jarPath, bytes.data(), bytes.size());
}

bool locateData() {
    copyBundledJar();
    std::string message = std::string(utf8(kTitle)) + " needs the original game's data, which is not included.\n\nSelect your own copy of:\n"
                          + kExpectedJarName;
    for (;;) {
        if (exists(g_jarPath)) {
            bool verified = false;
            const std::string err = loadJar(g_jarPath, verified);
            if (err.empty()) {
                if (verified || g_settings.jar == "accepted") return true;
                if (ask("This JAR is not the verified build:\n" + std::string(kExpectedJarName)
                        + "\n\nIt has the expected resource layout, so it may still work, but it has not been tested. Use it anyway?", "Use it", "Choose another")) {
                    g_settings.jar = "accepted";
                    saveSettings();
                    return true;
                }
                message = "Select your own copy of:\n" + std::string(kExpectedJarName);
            } else {
                message = err + "\n\nSelect your own copy of:\n" + kExpectedJarName;
            }
            g_jar.clear();
            std::remove(g_jarPath.c_str());
        }
        JNIEnv* e = env();
        jstring m = jstr(e, message);
        callVoid("requestJar", "(Ljava/lang/String;)V", m);
        e->DeleteLocalRef(m);
        const int r = waitFor("jarState");
        if (r != 1) return false;  // cancelled or the app is closing
        g_settings.jar.clear();
    }
}

// ---------------------------------------------------------------- rendering (OpenGL ES 2)

GLuint g_frameTex = 0, g_quadProgram = 0, g_shapeProgram = 0, g_textProgram = 0;
int g_texW = 0, g_texH = 0;
struct TextTexture { GLuint tex = 0; int w = 0, h = 0; double used = 0; };
std::map<std::string, TextTexture> g_texts;

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        logLine(std::string("shader: ") + log);
    }
    return s;
}
GLuint program(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, compile(GL_VERTEX_SHADER, vs));
    glAttachShader(p, compile(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(p, 0, "pos");
    glBindAttribLocation(p, 1, "uv");
    glLinkProgram(p);
    return p;
}

const char* kVs = R"(attribute vec2 pos; attribute vec2 uv; varying vec2 v; uniform vec2 screen;
void main() { v = uv; gl_Position = vec4(pos.x / screen.x * 2.0 - 1.0, 1.0 - pos.y / screen.y * 2.0, 0.0, 1.0); })";
// The engine's pixels are 0xAARRGGBB words: little-endian bytes B, G, R, A, uploaded as RGBA.
const char* kFrameFs = R"(precision mediump float; varying vec2 v; uniform sampler2D tex;
void main() { gl_FragColor = vec4(texture2D(tex, v).bgr, 1.0); })";
// The touch controls' shapes by signed distance (touch_controls.h Shape): v runs over the quad in
// pixels from the shape's centre. mode 0 a rounded box (ring > 0: an outline that wide; sector: only
// the wedge from sector.x to sector.y radians clockwise from up, outside radius sector.z), 1 a
// round-capped line from seg.xy to seg.zw (ring: half its thickness), 2 a grid of dots (dots: spacing,
// radius). blur softens the edge; color fades to color2 towards the bottom.
const char* kShapeFs = R"(#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 v;
uniform vec4 color; uniform vec4 color2; uniform vec2 half; uniform float radius; uniform float ring; uniform float blur;
uniform vec3 sector; uniform float mode; uniform vec4 seg; uniform vec2 dots;
void main() {
  float d;
  if (mode > 1.5) {
    if (abs(v.x) > half.x || abs(v.y) > half.y) discard;
    vec2 c = mod(v + half, dots.x) - 0.5 * dots.x;
    d = length(c) - dots.y;
  } else if (mode > 0.5) {
    vec2 pa = v - seg.xy, ba = seg.zw - seg.xy;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 0.0001), 0.0, 1.0);
    d = length(pa - ba * h) - ring;
  } else {
    float r = min(radius, min(half.x, half.y));
    vec2 q = abs(v) - (half - vec2(r));
    d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    if (ring > 0.0) d = abs(d + ring * 0.5) - ring * 0.5;
  }
  float a = clamp(0.5 - d / max(blur, 1.0), 0.0, 1.0);
  if (sector.y > sector.x) {
    float len = length(v), span = sector.y - sector.x;
    float t = mod(atan(v.x, -v.y) - sector.x, 6.2831853);
    float inside = t <= span ? min(t, span - t) : -min(t - span, 6.2831853 - t);
    a *= clamp(inside * len + 0.5, 0.0, 1.0) * clamp(len - sector.z + 0.5, 0.0, 1.0);
  }
  vec4 c = mix(color, color2, clamp(v.y / (2.0 * half.y) + 0.5, 0.0, 1.0));
  gl_FragColor = vec4(c.rgb, c.a * a);
})";
const char* kTextFs = R"(precision mediump float; varying vec2 v; uniform sampler2D tex; uniform vec4 color;
void main() { gl_FragColor = vec4(color.rgb, color.a * texture2D(tex, v).a); })";

void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1) {
    const GLfloat verts[] = {x, y, u0, v0, x + w, y, u1, v0, x, y + h, u0, v1, x + w, y + h, u1, v1};
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, verts);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, verts + 2);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
void setColor(GLuint prog, std::uint32_t argb) {
    glUniform4f(glGetUniformLocation(prog, "color"), ((argb >> 16) & 255) / 255.0f, ((argb >> 8) & 255) / 255.0f, (argb & 255) / 255.0f,
                (argb >> 24) / 255.0f);
}

// ui: the touch controls' face (J2meActivity.uiTextBitmap), else the plain overlay text.
const TextTexture* textTexture(const std::string& text, int px, bool ui = false) {
    const std::string key = (ui ? "u" : "") + std::to_string(px) + ":" + text;
    auto it = g_texts.find(key);
    if (it != g_texts.end()) { it->second.used = now(); return &it->second; }
    if (g_texts.size() > 256) {
        for (auto& kv : g_texts) glDeleteTextures(1, &kv.second.tex);
        g_texts.clear();
    }
    JNIEnv* e = env();
    jstring s = jstr(e, text);
    std::vector<int> b = callInts(ui ? "uiTextBitmap" : "textBitmap", "(Ljava/lang/String;I)[I", s, px);
    e->DeleteLocalRef(s);
    if (b.size() < 2 || b[0] <= 0 || b[1] <= 0 || b.size() < 2 + static_cast<std::size_t>(b[0]) * b[1]) return nullptr;
    TextTexture t;
    t.w = b[0];
    t.h = b[1];
    std::vector<std::uint8_t> alpha(static_cast<std::size_t>(t.w) * t.h);
    for (std::size_t i = 0; i < alpha.size(); ++i) alpha[i] = static_cast<std::uint8_t>(static_cast<std::uint32_t>(b[2 + i]) >> 24);
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, t.w, t.h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, alpha.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    t.used = now();
    return &(g_texts[key] = t);
}

void drawText(const std::string& text, float cx, float cy, float px, std::uint32_t argb, bool left = false, bool ui = false) {
    const TextTexture* t = textTexture(text, std::max(8, static_cast<int>(px + 0.5f)), ui);
    if (!t) return;
    glUseProgram(g_textProgram);
    glUniform2f(glGetUniformLocation(g_textProgram, "screen"), static_cast<float>(g_screenW), static_cast<float>(g_screenH));
    setColor(g_textProgram, argb);
    glBindTexture(GL_TEXTURE_2D, t->tex);
    const float x = left ? cx : cx - t->w / 2.0f;
    quad(x, cy - t->h / 2.0f, static_cast<float>(t->w), static_cast<float>(t->h), 0, 0, 1, 1);
}

void setColor2(GLuint prog, const char* name, std::uint32_t argb) {
    glUniform4f(glGetUniformLocation(prog, name), ((argb >> 16) & 255) / 255.0f, ((argb >> 8) & 255) / 255.0f, (argb & 255) / 255.0f,
                (argb >> 24) / 255.0f);
}

void drawShape(const touch::Shape& s) {
    if (s.type == touch::Shape::Text) { drawText(s.text, s.x, s.y, s.h, s.argb, false, true); return; }
    const GLuint p = g_shapeProgram;
    glUseProgram(p);
    glUniform2f(glGetUniformLocation(p, "screen"), static_cast<float>(g_screenW), static_cast<float>(g_screenH));
    setColor2(p, "color", s.argb);
    setColor2(p, "color2", s.argb2 ? s.argb2 : s.argb);
    glUniform1f(glGetUniformLocation(p, "blur"), s.blur);
    glUniform3f(glGetUniformLocation(p, "sector"), s.sector0 * 0.01745329f, s.sector1 * 0.01745329f, s.inner);
    const float pad = s.blur + 2;
    if (s.type == touch::Shape::Line) {
        const float cx = (s.x + s.w) * 0.5f, cy = (s.y + s.h) * 0.5f, t = s.stroke * 0.5f;
        const float hw = std::fabs(s.w - s.x) * 0.5f + t + pad, hh = std::fabs(s.h - s.y) * 0.5f + t + pad;
        glUniform1f(glGetUniformLocation(p, "mode"), 1.0f);
        glUniform1f(glGetUniformLocation(p, "ring"), t);
        glUniform4f(glGetUniformLocation(p, "seg"), s.x - cx, s.y - cy, s.w - cx, s.h - cy);
        glUniform2f(glGetUniformLocation(p, "half"), hw, hh);
        quad(cx - hw, cy - hh, hw * 2, hh * 2, -hw, -hh, hw, hh);
        return;
    }
    const float hw = s.w / 2, hh = s.h / 2;
    glUniform2f(glGetUniformLocation(p, "half"), hw, hh);
    if (s.type == touch::Shape::Dots) {
        glUniform1f(glGetUniformLocation(p, "mode"), 2.0f);
        glUniform1f(glGetUniformLocation(p, "ring"), 0.0f);
        glUniform2f(glGetUniformLocation(p, "dots"), std::max(2.0f, s.stroke), s.radius);
        quad(s.x - hw, s.y - hh, s.w, s.h, -hw, -hh, hw, hh);
        return;
    }
    glUniform1f(glGetUniformLocation(p, "mode"), 0.0f);
    glUniform1f(glGetUniformLocation(p, "radius"), s.radius);
    glUniform1f(glGetUniformLocation(p, "ring"), s.stroke);
    quad(s.x - hw - pad, s.y - hh - pad, s.w + pad * 2, s.h + pad * 2, -hw - pad, -hh - pad, hw + pad, hh + pad);
}

bool initGraphics() {
    if (g_display == EGL_NO_DISPLAY) {
        g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        eglInitialize(g_display, nullptr, nullptr);
        const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                                EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
        EGLint n = 0;
        eglChooseConfig(g_display, attrs, &g_config, 1, &n);
        if (n < 1) { logLine("egl: no config"); return false; }
    }
    g_surface = eglCreateWindowSurface(g_display, g_config, g_app->window, nullptr);
    if (g_context == EGL_NO_CONTEXT) {
        const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        g_context = eglCreateContext(g_display, g_config, EGL_NO_CONTEXT, ctx);
    }
    if (eglMakeCurrent(g_display, g_surface, g_surface, g_context) != EGL_TRUE) {
        // the context was lost with the old surface: make everything again
        eglDestroyContext(g_display, g_context);
        const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        g_context = eglCreateContext(g_display, g_config, EGL_NO_CONTEXT, ctx);
        g_quadProgram = 0;
        if (eglMakeCurrent(g_display, g_surface, g_surface, g_context) != EGL_TRUE) { logLine("egl: makeCurrent failed"); return false; }
    }
    eglSwapInterval(g_display, 1);
    if (!g_quadProgram || !glIsProgram(g_quadProgram)) {
        g_quadProgram = program(kVs, kFrameFs);
        g_shapeProgram = program(kVs, kShapeFs);
        g_textProgram = program(kVs, kTextFs);
        g_frameTex = 0;
        g_texW = g_texH = 0;
        g_texts.clear();
    }
    EGLint w = 0, h = 0;
    eglQuerySurface(g_display, g_surface, EGL_WIDTH, &w);
    eglQuerySurface(g_display, g_surface, EGL_HEIGHT, &h);
    g_screenW = w;
    g_screenH = h;
    return true;
}

void termGraphics() {
    if (g_display == EGL_NO_DISPLAY) return;
    eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g_surface != EGL_NO_SURFACE) eglDestroySurface(g_display, g_surface);
    g_surface = EGL_NO_SURFACE;
}

void present() {
    if (g_surface == EGL_NO_SURFACE) return;
    EGLint w = 0, h = 0;
    eglQuerySurface(g_display, g_surface, EGL_WIDTH, &w);
    eglQuerySurface(g_display, g_surface, EGL_HEIGHT, &h);
    if (w != g_screenW || h != g_screenH) {
        g_screenW = w;
        g_screenH = h;
        relayout();
    }
    glViewport(0, 0, g_screenW, g_screenH);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    gameapi::Frame f = gameapi::frame();
    if (f.pixels && f.width > 0) {
        if (!g_frameTex) glGenTextures(1, &g_frameTex);
        glBindTexture(GL_TEXTURE_2D, g_frameTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        if (f.width != g_texW || f.height != g_texH) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, f.width, f.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, f.pixels);
            g_texW = f.width;
            g_texH = f.height;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            relayout();
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f.width, f.height, GL_RGBA, GL_UNSIGNED_BYTE, f.pixels);
        }
        const GLint filter = g_settings.smooth ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glDisable(GL_BLEND);
        glUseProgram(g_quadProgram);
        glUniform2f(glGetUniformLocation(g_quadProgram, "screen"), static_cast<float>(g_screenW), static_cast<float>(g_screenH));
        quad(std::round(g_picture.x), std::round(g_picture.y), std::round(g_picture.w), std::round(g_picture.h), 0, 0, 1, 1);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (g_touch) {
        std::vector<touch::Shape> shapes;
        g_touch->draw(shapes);
        for (const auto& s : shapes) drawShape(s);
        // GAME'S TOUCH CONTROLS: AUTO hides the game's own while these are on screen
        const bool shown = g_touch->visible() && !g_touch->editing();
        if (GAME_OWN_TOUCH_CONTROLS && shown && !g_touchControlsShown && g_settings.gameTouch == GameTouchAuto) {
            static bool told = false;
            if (!told) overlay("THE GAME'S OWN TOUCH BUTTONS ARE HIDDEN WHILE THESE ARE ON (PC OPTIONS > TOUCH)", 4.0);
            told = true;
        }
        g_touchControlsShown = shown;
    }
    const std::string text = overlayText();
    if (!text.empty()) {
        const float px = std::max(14.0f, std::min(g_screenW, g_screenH) * 0.03f);
        std::stringstream lines(text);
        std::string line;
        float y = px * 1.2f;
        while (std::getline(lines, line)) {
            drawText(line, px, y, px, 0xffffdc78u, true);
            y += px * 1.3f;
        }
    }
    eglSwapBuffers(g_display, g_surface);
}

// ---------------------------------------------------------------- input

// Android key code -> Windows virtual key (host_keys.h), for keyboards.
int virtualKey(int32_t code) {
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z) return 'A' + (code - AKEYCODE_A);
    if (code >= AKEYCODE_0 && code <= AKEYCODE_9) return '0' + (code - AKEYCODE_0);
    if (code >= AKEYCODE_NUMPAD_0 && code <= AKEYCODE_NUMPAD_9) return VK_NUMPAD0 + (code - AKEYCODE_NUMPAD_0);
    if (code >= AKEYCODE_F1 && code <= AKEYCODE_F12) return VK_F1 + (code - AKEYCODE_F1);
    switch (code) {
        case AKEYCODE_DPAD_LEFT: return VK_LEFT;
        case AKEYCODE_DPAD_RIGHT: return VK_RIGHT;
        case AKEYCODE_DPAD_UP: return VK_UP;
        case AKEYCODE_DPAD_DOWN: return VK_DOWN;
        case AKEYCODE_DPAD_CENTER: case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER: return VK_RETURN;
        case AKEYCODE_SPACE: return VK_SPACE;
        case AKEYCODE_ESCAPE: case AKEYCODE_BACK: return VK_ESCAPE;
        case AKEYCODE_TAB: return VK_TAB;
        case AKEYCODE_DEL: return VK_BACK;
        case AKEYCODE_FORWARD_DEL: return VK_DELETE;
        case AKEYCODE_SHIFT_LEFT: return VK_SHIFT;
        case AKEYCODE_SHIFT_RIGHT: return VK_SHIFT;
        case AKEYCODE_CTRL_LEFT: case AKEYCODE_CTRL_RIGHT: return VK_CONTROL;
        case AKEYCODE_ALT_LEFT: case AKEYCODE_ALT_RIGHT: return VK_MENU;
        case AKEYCODE_STAR: case AKEYCODE_NUMPAD_MULTIPLY: return VK_MULTIPLY;
        case AKEYCODE_POUND: case AKEYCODE_NUMPAD_DIVIDE: return VK_DIVIDE;
        case AKEYCODE_COMMA: return VK_OEM_COMMA;
        case AKEYCODE_PERIOD: return VK_OEM_PERIOD;
        case AKEYCODE_SLASH: return VK_OEM_2;
        case AKEYCODE_SEMICOLON: return VK_OEM_1;
        case AKEYCODE_APOSTROPHE: return VK_OEM_7;
        case AKEYCODE_LEFT_BRACKET: return VK_OEM_4;
        case AKEYCODE_RIGHT_BRACKET: return VK_OEM_6;
        case AKEYCODE_MINUS: return VK_OEM_MINUS;
        case AKEYCODE_EQUALS: return VK_OEM_PLUS;
        case AKEYCODE_PAGE_UP: return VK_PRIOR;
        case AKEYCODE_PAGE_DOWN: return VK_NEXT;
        case AKEYCODE_MOVE_HOME: return VK_HOME;
        case AKEYCODE_MOVE_END: return VK_END;
        case AKEYCODE_INSERT: return VK_INSERT;
        default: return 0;
    }
}

// Gamepad key code -> button bit (Xbox positions: A bottom, B right, X left, Y top).
unsigned padButton(int32_t code) {
    switch (code) {
        case AKEYCODE_BUTTON_A: return PadA;
        case AKEYCODE_BUTTON_B: return PadB;
        case AKEYCODE_BUTTON_X: return PadX;
        case AKEYCODE_BUTTON_Y: return PadY;
        case AKEYCODE_BUTTON_L1: return PadLB;
        case AKEYCODE_BUTTON_R1: return PadRB;
        case AKEYCODE_BUTTON_L2: return PadLT;
        case AKEYCODE_BUTTON_R2: return PadRT;
        case AKEYCODE_BUTTON_START: return PadStart;
        case AKEYCODE_BUTTON_SELECT: return PadBack;
        case AKEYCODE_BUTTON_THUMBL: return PadLS;
        case AKEYCODE_BUTTON_THUMBR: return PadRS;
        default: return 0;
    }
}

bool fromGamepad(AInputEvent* e) {
    const int32_t src = AInputEvent_getSource(e);
    return (src & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK;
}

void padChanged() {
    if (!g_padSeen) overlay("Gamepad connected");
    g_padSeen = true;
    g_pad.buttons = g_padKeys | g_padAxes;
    padUpdate(g_pad);
}

int32_t onKey(AInputEvent* e) {
    const int32_t code = AKeyEvent_getKeyCode(e), action = AKeyEvent_getAction(e);
    if (code == AKEYCODE_VOLUME_UP || code == AKEYCODE_VOLUME_DOWN || code == AKEYCODE_VOLUME_MUTE) return 0;
    if (action == AKEY_EVENT_ACTION_MULTIPLE) return 1;
    const bool down = action == AKEY_EVENT_ACTION_DOWN;
    if (down && AKeyEvent_getRepeatCount(e) > 0) return 1;
    if (g_touch && g_touch->editing()) {
        if (down && (code == AKEYCODE_BACK || code == AKEYCODE_BUTTON_B || code == AKEYCODE_ESCAPE)) g_touch->finishEdit();
        return 1;
    }
    if (fromGamepad(e) || padButton(code)) {
        unsigned bit = padButton(code);
        switch (code) {
            case AKEYCODE_DPAD_UP: bit = PadUp; break;
            case AKEYCODE_DPAD_DOWN: bit = PadDown; break;
            case AKEYCODE_DPAD_LEFT: bit = PadLeft; break;
            case AKEYCODE_DPAD_RIGHT: bit = PadRight; break;
            default: break;
        }
        if (bit) {
            if (down) g_padKeys |= bit;
            else g_padKeys &= ~bit;
            padChanged();
            return 1;
        }
        if (code == AKEYCODE_BACK) return 1;  // a pad's B falls back to Back when unhandled; B is handled above
    }
    const int vk = virtualKey(code);
    if (!vk) return 0;
    if (down) keyDown(vk);
    else keyUp(vk);
    return 1;
}

int32_t onMotion(AInputEvent* e) {
    const int32_t src = AInputEvent_getSource(e);
    if ((src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
        g_pad.lx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_X, 0);
        g_pad.ly = -AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_Y, 0);
        const float hx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_X, 0), hy = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_Y, 0);
        const float lt = std::max(AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_LTRIGGER, 0), AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_BRAKE, 0));
        const float rt = std::max(AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_RTRIGGER, 0), AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_GAS, 0));
        unsigned axes = 0;
        if (hx < -0.5f) axes |= PadLeft;
        if (hx > 0.5f) axes |= PadRight;
        if (hy < -0.5f) axes |= PadUp;
        if (hy > 0.5f) axes |= PadDown;
        if (lt > 0.25f) axes |= PadLT;
        if (rt > 0.25f) axes |= PadRT;
        g_padAxes = axes;
        padChanged();
        return 1;
    }
    if (!g_touch || (src & AINPUT_SOURCE_TOUCHSCREEN) != AINPUT_SOURCE_TOUCHSCREEN) return 0;
    const int32_t action = AMotionEvent_getAction(e);
    const int32_t kind = action & AMOTION_EVENT_ACTION_MASK;
    const std::size_t index = static_cast<std::size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    switch (kind) {
        case AMOTION_EVENT_ACTION_DOWN: case AMOTION_EVENT_ACTION_POINTER_DOWN: {
            const int id = AMotionEvent_getPointerId(e, index);
            const float x = AMotionEvent_getX(e, index), y = AMotionEvent_getY(e, index);
            if (GAME_POINTER && g_gamePointer < 0 && g_picture.contains(x, y) && !g_touch->claims(x, y)) {
                g_gamePointer = id;  // the phone's touch screen: one finger at a time
                noteInputDevice(InputDevice::Touch);
                int gx, gy;
                gamePoint(x, y, gx, gy);
                gamePointer('P', gx, gy);
                break;
            }
            g_touch->pointerDown(id, x, y);
            break;
        }
        case AMOTION_EVENT_ACTION_MOVE:
            for (std::size_t i = 0; i < AMotionEvent_getPointerCount(e); ++i) {
                const int id = AMotionEvent_getPointerId(e, i);
                if (id == g_gamePointer) {
                    int gx, gy;
                    gamePoint(AMotionEvent_getX(e, i), AMotionEvent_getY(e, i), gx, gy);
                    gamePointer('D', gx, gy);
                } else {
                    g_touch->pointerMove(id, AMotionEvent_getX(e, i), AMotionEvent_getY(e, i));
                }
            }
            break;
        case AMOTION_EVENT_ACTION_UP: case AMOTION_EVENT_ACTION_POINTER_UP: {
            const int id = AMotionEvent_getPointerId(e, index);
            if (id == g_gamePointer) {
                int gx, gy;
                gamePoint(AMotionEvent_getX(e, index), AMotionEvent_getY(e, index), gx, gy);
                gamePointer('R', gx, gy);
                g_gamePointer = -1;
            } else {
                g_touch->pointerUp(id);
            }
            break;
        }
        case AMOTION_EVENT_ACTION_CANCEL:
            g_touch->cancelAll();
            if (g_gamePointer >= 0) { gamePointer('R', g_lastGameX, g_lastGameY); g_gamePointer = -1; }
            break;
        default: break;
    }
    return 1;
}

int32_t onInput(android_app*, AInputEvent* e) {
    if (!g_started) return 0;
    switch (AInputEvent_getType(e)) {
        case AINPUT_EVENT_TYPE_KEY: return onKey(e);
        case AINPUT_EVENT_TYPE_MOTION: return onMotion(e);
        default: return 0;
    }
}

// ---------------------------------------------------------------- lifecycle

void onCommand(android_app* app, int32_t cmd) {
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window && initGraphics()) relayout();
            break;
        case APP_CMD_TERM_WINDOW: termGraphics(); break;
        case APP_CMD_WINDOW_RESIZED: case APP_CMD_CONFIG_CHANGED: case APP_CMD_CONTENT_RECT_CHANGED: relayout(); break;
        case APP_CMD_GAINED_FOCUS: g_focused = true; break;
        case APP_CMD_LOST_FOCUS: g_focused = false; break;
        case APP_CMD_RESUME: g_resumed = true; break;
        case APP_CMD_PAUSE: g_resumed = false; saveSettings(); break;
        case APP_CMD_SAVE_STATE: saveSettings(); break;
        case APP_CMD_DESTROY: g_quit = true; break;
        default: break;
    }
    updateActive();
}

void pumpEvents() {
    int events = 0;
    android_poll_source* source = nullptr;
    while (ALooper_pollOnce(0, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
        if (source) source->process(g_app, source);
        if (g_app->destroyRequested) return;
    }
}

void startGame() {
    defaultBindings(g_settings);
    std::vector<std::uint8_t> bytes;
    const bool hadSettings = readFile(g_settingsPath, bytes) && parseSettings(std::string(bytes.begin(), bytes.end()), g_settings);
    platform::applyOrientation();
    if (!locateData()) { g_quit = true; return; }
    if (!hadSettings) saveSettings();
    g_touch = new touch::Controls();
    g_touch->onPress = [] { callVoid("vibrate", "()V"); };
    g_logicalWidth = kBaseW;
    relayout();
    gameapi::Options options = gameOptions();
    options.optionsMenu = true;
    gameapi::configure(options);
    gameapi::start(static_cast<std::int64_t>(now() * 1e6), false);
    g_started = true;
    relayout();
    updateActive();
    if (!hadSettings)
        overlay("Settings are in the game's menu: PC OPTIONS (touch controls, gamepad, controls, display).\n"
                "Touch: PC OPTIONS > TOUCH to hide, resize or move the controls.", 8.0);
}

} // namespace

void android_main(android_app* app) {
    g_app = app;
    app->onAppCmd = onCommand;
    app->onInputEvent = onInput;
    g_vm = app->activity->vm;
    pthread_key_create(&g_envKey, detachThread);
    JNIEnv* e = nullptr;
    g_vm->AttachCurrentThread(&e, nullptr);
    g_activity = e->NewGlobalRef(app->activity->clazz);
    g_activityClass = static_cast<jclass>(e->NewGlobalRef(e->GetObjectClass(app->activity->clazz)));
    g_filesDir = app->activity->internalDataPath ? app->activity->internalDataPath : ".";
    mkdir(g_filesDir.c_str(), 0700);
    g_saveDir = g_filesDir + "/saves";
    mkdir(g_saveDir.c_str(), 0700);
    g_cacheDir = g_filesDir + "/cache";
    mkdir(g_cacheDir.c_str(), 0700);
    g_settingsPath = g_filesDir + "/settings.ini";
    g_jarPath = g_filesDir + "/game.jar";

    // wait for the first window (dialogs need the activity on screen)
    while (!app->destroyRequested && !app->window) {
        int events = 0;
        android_poll_source* source = nullptr;
        if (ALooper_pollOnce(-1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0 && source) source->process(app, source);
    }
    if (!app->destroyRequested) startGame();

    double tick = gameapi::tickSeconds(), last = now(), accumulator = 0, fpsStart = last, lastFrame = 0;
    int fpsFrames = 0;
    bool fresh = true;
    while (!app->destroyRequested && !g_quit) {
        int events = 0;
        android_poll_source* source = nullptr;
        // block while nothing runs; otherwise drain events and go on (eglSwapBuffers paces the loop)
        while (ALooper_pollOnce(g_active ? 0 : -1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested || g_active) break;
        }
        if (app->destroyRequested || !g_started) continue;
        if (gameapi::finished()) { ANativeActivity_finish(app->activity); g_quit = true; break; }
        if (g_padSeen) padUpdate(g_pad);
        const double t = now();
        double dt = std::min(t - last, 0.25);
        last = t;
        if (!g_active) { accumulator = 0; continue; }
        accumulator += dt;
        int ran = 0;
        while (accumulator >= tick && ran < 3) {
            ++g_tickCount;
            gameapi::tick();
            afterTick();
            accumulator -= tick;
            tick = gameapi::tickSeconds();
            ++ran;
            fresh = true;
        }
        if (ran == 3) accumulator = 0;
        const bool interpolate = g_settings.interpolation && g_settings.fps != kNativeFps;
        bool draw = fresh || (g_touch && g_touch->visible());
        if (interpolate) draw = gameapi::renderInterpolated(std::clamp(accumulator / tick, 0.0, 1.0)) || draw;
        // a 30 fps cap skips every other refresh; native draws only fresh ticks
        if (g_settings.fps > 0 && g_settings.fps != kNativeFps && t - lastFrame < 1.0 / g_settings.fps - 0.004) draw = false;
        if (draw) {
            present();
            lastFrame = t;
            fresh = false;
            ++fpsFrames;
        } else {
            usleep(2000);
        }
        if (t - fpsStart >= 0.5) {
            setFpsShown(fpsFrames / (t - fpsStart));
            fpsFrames = 0;
            fpsStart = t;
        }
    }
    if (g_started) {
        gameapi::shutdown();
        callVoid("stopSound", "()V");
        saveSettings();
    }
    termGraphics();
    if (g_display != EGL_NO_DISPLAY) {
        if (g_context != EGL_NO_CONTEXT) eglDestroyContext(g_display, g_context);
        eglTerminate(g_display);
    }
    delete g_touch;
    g_touch = nullptr;
}
