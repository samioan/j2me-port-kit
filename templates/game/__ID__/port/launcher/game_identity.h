// What the launcher says and looks for: the one place that names the game.
#pragma once

#define GAME_GAME_TITLE L"@@TITLE@@"
#define GAME_GAME_TITLE_A "@@TITLE@@"
#define GAME_LAUNCHER_TITLE L"@@TITLE@@ Remastered"
#define GAME_LAUNCHER_TITLE_A "@@TITLE@@ Remastered"
// The supported build, as players know it (the picker and first-run hints).
#define GAME_BUILD_HINT L"@@BUILD@@ (@@JAR@@)"
// Package layout (updater.cpp's check, the Play button).
#define GAME_LAUNCHER_EXE_LOWER "@@SHORT_LOWER@@.exe"
#define GAME_LAUNCHER_EXE_W L"@@SHORT@@.exe"
#define GAME_GAME_EXE_LOWER "bin/@@EXE@@.exe"
#define GAME_GAME_EXE_W L"@@EXE@@.exe"
// The short name: the installed JAR (game/<short>.jar), the window class, the update user agent and
// the release asset name (<short>Remastered-vX.Y.Z-win64.zip). The launcher exe is <short>.exe.
#define GAME_GAME_SHORT_A "@@SHORT@@"
#define GAME_GAME_SHORT_W L"@@SHORT@@"
#define GAME_GAME_EXE_A "@@EXE@@.exe"
// Window scales the launcher offers (whole multiples of @@BASE_W@@x@@BASE_H@@ that fit a 1080p screen).
#define GAME_SCALE_CHOICES @@SCALE_CHOICES@@
