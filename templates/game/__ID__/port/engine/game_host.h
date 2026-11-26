// @@TITLE@@'s identity for the kit's host, checker and launcher (kit/host/host_util.h includes this):
// the supported JAR, what the MIDlet and handset report, the original screen and the files the engine
// opens. Free of <windows.h> and of generated headers.
#pragma once
#include <string>
#include <vector>

// The PC input buffer (CONTROLS > INPUT BUFFER): 1 once tools/port_java/PortConfig.java has
// `static boolean inputBuffer` and `static void inputTick()` patched in where the game latches its
// keys (kit/docs/PLAYBOOK.md, controls). engine_glue.cpp then passes Options.inputBuffer on.
#define GAME_INPUT_BUFFER 0
// Touch: 1 for a game with pointerPressed/Dragged/Released (port.json oracle.pointer); the checker
// then plays the scripts' P/D/R events and the hosts deliver touches (engine_glue.cpp's pointer*).
#define GAME_POINTER 0
// A touch game that draws its own on-screen buttons: 1 once tools/port_patches.py wraps their drawing
// and hit tests in `if (PortNative.gameTouchControls())` (kit/docs/references/android.md, touch games).
// The host then offers GAME'S TOUCH CONTROLS (AUTO hides them while the kit's touch controls are shown).
#define GAME_OWN_TOUCH_CONTROLS 0

namespace gameapi {
// The original handset's screen; the port widens it.
constexpr int kBaseWidth = @@BASE_W@@, kBaseHeight = @@BASE_H@@;
} // namespace gameapi

namespace j2mehost {

// @@BUILD@@ (@@JAR@@).
constexpr const char* kExpectedJarSha256 = "@@SHA256@@";
constexpr const char* kExpectedJarName = "@@TITLE@@ (@@JAR@@)";
constexpr const wchar_t* kTitle = L"@@TITLE@@";
constexpr const wchar_t* kUserFolder = L"@@SHORT@@";              // %LOCALAPPDATA%\<this>: save and settings
constexpr const wchar_t* kWindowClass = L"@@SHORT@@Window";
constexpr const wchar_t* kDevDataDir = L"@@ID@@\\extracted";        // tried upwards from the exe in a checkout
constexpr const char* kCheckDataDir = "@@ID@@/extracted";           // the checker's default --data
constexpr const char* kSaveRecord = "save";                       // TODO: the record store --save-in/--save-out use
// What the MIDlet and the handset report (manifest values; the platform the game expects).
constexpr const char* kMidletVersion = "@@MIDLET_VERSION@@";
constexpr const char* kMidletName = "@@MIDLET_NAME@@";
constexpr const char* kPlatform = "@@PLATFORM@@";                  // TODO: microedition.platform, if the game reads it
// The JAR's manifest: what MIDlet.getAppProperty returns, null for other keys (tools/scenarios.py
// gives the oracle the same table).
inline const char* appProperty(const std::string& key) {
    static const char* const kManifest[][2] = {@@MANIFEST_CPP@@};
    for (const auto& kv : kManifest) if (key == kv[0]) return kv[1];
    return nullptr;
}

// Display. TODO: kNativeFps = 1000 / the game's frame time (its run() loop's sleep or yield target).
constexpr int kNativeFps = 15;
constexpr int kStartWidth = @@WIDE_W@@;                              // the first window's width (auto mode)
constexpr int kWidthChoices[] = {@@WIDTH_CHOICES@@};
constexpr const char* kWidthHelp = "@@WIDTH_HELP@@";
constexpr const wchar_t* kWidthHelpW = L"@@WIDTH_HELP_SHORT@@";

// Files the engine opens, used to validate a data directory. TODO: keep only what the engine needs
// (j2pk new listed the JAR's resources).
inline const std::vector<std::string>& requiredDataFiles() {
    static const std::vector<std::string> files{@@DATA_FILES@@};
    return files;
}

} // namespace j2mehost
