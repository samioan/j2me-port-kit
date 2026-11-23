// HD 3D: the software 3D renderers' triangles, kept per paint so a host with a GPU can draw them at
// the window's resolution instead of showing the screen's pixels stretched.
//
// The game draws into one screen image (240 or the widened width x 320): 2D calls and 3D flushes
// interleaved. While a host has capture on, every 3D flush into the screen's Graphics is still drawn
// in software (the screen image stays exactly what it was), and additionally kept as a Flush: the
// flush's triangles in screen pixels, its clip, and what the 2D calls drew between it and the next
// flush. A host composes the frame in order:
//
//   base                         the screen as it was when the paint's first flush began
//   flush 0 triangles            at any resolution, scissored to the flush's clip, depth per flush
//   flush 0 above                the screen pixels the 2D calls changed after flush 0 (premultiplied:
//                                alpha 0 where nothing changed, so the HD 3D shows through)
//   flush 1 triangles, above...
//
// That is the paint's own order, so HUD text over the 3D band, overlays blended over the HUD and
// panels drawn over the world come out as on the phone, only with the 3D sharp. A 2D pixel that
// happens to have exactly the colour the software 3D had under it counts as unchanged (the HD 3D
// shows there); 2D drawn translucently over 3D keeps the low-resolution 3D under it.
//
// Nothing here changes game state or the screen image: the checker and the oracle never enable it.
// Free of generated headers and <windows.h>: the platform host includes it.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

namespace j2me {
struct Graphics;
struct Image;
struct Object;
} // namespace j2me

namespace j2me::hd3d {

struct Vertex {
    float x, y;          // screen pixels (the paint's surface, translation applied), pixel centres at +0.5
    float z;             // view depth (>= 1); 1/z is affine in screen space
    float u, v;          // texel coordinates (the texel is floor(u), floor(v), clamped to the texture)
    float light;         // per-vertex lighting, 0..1 multiplies the colour (above 1 leaves it)
    std::uint32_t color; // 0xRRGGBB for an untextured triangle
};

// A texture as the renderer has it: 8-bit indices and a 256-entry palette. serial is unique for the
// life of the process (a new texture never reuses one), so a host can cache its GPU copy by it.
struct TextureView {
    std::uint64_t serial = 0;
    int width = 0, height = 0;
    const std::uint8_t* index = nullptr;    // width * height, top row first
    const std::uint32_t* palette = nullptr; // 256 entries, 0xAARRGGBB (alpha ignored)
};

// Consecutive triangles with the same state, in the order the software renderer drew them
// (opaque first, then the blended ones far to near).
struct Batch {
    std::uint32_t first = 0, count = 0; // vertices (3 per triangle)
    int texture = -1;                   // index into Frame::textures, -1 untextured (Vertex::color)
    int blend = 0;                      // 0 opaque (depth test and write), 1 half, 2 add, 3 sub (test only)
    bool colorKey = false;              // palette index 0 is transparent
};

struct Flush {
    int clipX = 0, clipY = 0, clipW = 0, clipH = 0; // screen pixels, inside the screen
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    // What the paint's 2D calls drew after this flush (until the next flush or the end of the paint):
    // the screen pixels inside the changed pixels' bounds, row by row (aboveX1 - aboveX0 wide),
    // premultiplied 0xAARRGGBB: alpha 255 where a pixel changed, 0 (and black) elsewhere. Empty when
    // nothing changed.
    std::vector<std::uint32_t> above;
    int aboveX0 = 0, aboveY0 = 0, aboveX1 = 0, aboveY1 = 0; // screen pixels, x1 and y1 exclusive
};

struct Frame {
    int width = 0, height = 0;          // the screen image
    std::uint64_t serial = 0;           // increases with every captured paint
    std::vector<std::uint32_t> base;    // 0xFFRRGGBB, width * height
    std::vector<Flush> flushes;         // at least one
    std::vector<TextureView> textures;
    struct Hold;
    std::shared_ptr<Hold> hold;         // keeps the textures alive while the frame exists
};

// ---- host side
void setEnabled(bool on); // capture paints (off drops the current frame)
bool enabled();
// Some 3D reached the screen since the process started (the host offers its HD setting then).
bool used();
// The last paint's frame, or null when that paint drew no 3D on the screen (show the screen image).
// Valid until the next game tick.
std::shared_ptr<const Frame> current();

// ---- engine side (engine_sched.cpp and the renderers)
void beginPaint(Graphics* screen);
void endPaint(const Image& screen);
bool capturing(const Graphics* target); // the renderers ask for every flush that drew something
// A flush into the captured screen: before it draws, beginFlush (the screen's pixels before);
// after, endFlush (the pixels after). The flush's content is filled in between through the
// returned Flush and addTexture.
Flush& beginFlush(const Image& screen, int clipX, int clipY, int clipW, int clipH);
int addTexture(Object* owner, const TextureView& view); // returns the Frame::textures index
void endFlush(const Image& screen);

} // namespace j2me::hd3d
