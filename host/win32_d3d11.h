// Direct3D 11 presentation for the Windows host (host_win32.cpp).
//
// The screen image is a texture stretched to the window, as StretchDIBits did. When the paint drew
// 3D into the screen (runtime/hd3d.h), the frame is composed on the GPU instead: the screen as it was
// before the first 3D flush, each flush's triangles at the chosen resolution (depth-tested per flush,
// the software renderer's blend modes and colour key, perspective-correct texturing with the same
// texel rule), and over each flush the 2D the paint drew after it. The software renderer still runs,
// so the screen image, the checker and the oracle do not change.
//
// Shaders are compiled at start with d3dcompiler_47.dll (part of Windows 10 and later). Without it,
// without a Direct3D 11 device, or when the device is lost, the host falls back to GDI.
#pragma once
#include <windows.h>

#include <string>

#include "engine_api.h"

namespace j2mehost::d3d {

struct Picture {
    int x = 0, y = 0, w = 0, h = 0; // where the frame goes in the client area
};

struct PresentOptions {
    bool smooth = false;   // SOFT SCALING: linear filtering of the stretched 2D picture
    int resolution3d = 0;  // 0 the picture's size (native), 1 the original (no HD 3D), 2..4 that multiple of the screen
    int antialias = 0;     // MSAA samples for the 3D (0 or 1 off)
};

bool init(HWND window, std::string& error);
bool ready();
// Composes and presents a frame. text: the host's overlay (drawn with GDI on the back buffer).
// Returns false when the device was lost; the host then falls back to GDI (ready() is false).
bool present(const gameapi::Frame& frame, const Picture& picture, const PresentOptions& options, const std::wstring& text);
void shutdown();
// The next present also writes the back buffer to path (binary PPM) before showing it (--shot).
void requestShot(const std::wstring& path);

} // namespace j2mehost::d3d
