// HD 3D capture (runtime/hd3d.h) without game data: a paint with 2D under and over a Mascot Capsule
// flush keeps the screen before the flush, the flush's triangles in screen pixels with its clip, and
// exactly the pixels the 2D changed after it; the screen image itself is what it is without capture.
#include "hd3d.h"
#include "micro3d.h"
#include "midp.h"

#include <cstdio>
#include <vector>

// The host hooks the runtime calls (engine_check.cpp has the real ones): no data, no saves, no audio.
namespace j2me {
bool hostReadResource(const std::string&, std::vector<std::uint8_t>&) { return false; }
void hostLog(const std::string&) {}
bool hostLoadSave(const std::string&, std::vector<std::uint8_t>&) { return false; }
bool hostStoreSave(const std::string&, const std::vector<std::uint8_t>&) { return false; }
bool hostDeleteSave(const std::string&) { return false; }
std::vector<std::string> hostListSaves() { return {}; }
void hostAudioStart(const std::vector<std::uint8_t>&, int, int, int, int, std::int64_t) {}
void hostAudioGain(int, int) {}
void hostAudioStop(int) {}
bool hostAudioPlaying(int) { return false; }
std::string hostAppProperty(const std::string&) { return std::string(); }
std::string hostSystemProperty(const std::string&) { return std::string(); }
bool hostFontMetrics(const std::string&, int, int, int&, int&) { return false; }
bool hostGlyph(const std::string&, int, int, char16_t, int, int&, int&, std::vector<std::uint8_t>&) { return false; }
int hostPageCount() { return 0; }
std::string hostPageName(int) { return std::string(); }
int hostSettingCount(int) { return 0; }
std::string hostSettingName(int, int) { return std::string(); }
std::string hostSettingValue(int, int) { return std::string(); }
void hostSettingChange(int, int, int) {}
bool hostSettingCapturing() { return false; }
void hostSettingsClosed() {}
bool hostGameTouchControls() { return true; }
} // namespace j2me

using namespace j2me;

namespace {
int g_failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

// One paint: blue background, a green quad (Mascot, clipped to y 4..40, translated by 3), a red square over part of it.
std::vector<std::uint32_t> paint(bool capture) {
    hd3d::setEnabled(capture);
    Ref<Image> screen = Image::createImage(64, 48);
    Ref<Graphics> g = screen->getGraphics();
    hd3d::beginPaint(g.get());
    g->setColor(0x102030);
    g->fillRect(0, 0, 64, 48);
    g->translate(3, 0);
    g->setClip(0, 4, 64, 36);
    Ref<Graphics3D> g3 = jnew<Graphics3D>();
    Ref<FigureLayout> layout = jnew<FigureLayout>();
    layout->setScale(4096, 4096);
    layout->setCenter(0, 0);
    Ref<Effect3D> effect = jnew<Effect3D>();
    g3->bind(g);
    const Arr<jint> quad = Arr<jint>::of({8, 0, 100, 40, 0, 100, 40, 30, 100, 8, 30, 100});
    const Arr<jint> colors = Arr<jint>::of({0x00ff00});
    g3->renderPrimitives(nullptr, 0, 0, layout, effect, Graphics3D::PRIMITVE_QUADS | Graphics3D::PDATA_COLOR_PER_COMMAND, 1, quad, nullptr,
                         nullptr, colors);
    g3->flush();
    g3->release(g);
    g->translate(-3, 0);
    g->setClip(0, 0, 64, 48);
    g->setColor(0xff0000);
    g->fillRect(20, 10, 4, 5);
    hd3d::endPaint(*screen.get());
    return screen->pixels;
}
} // namespace

int main() {
    const std::vector<std::uint32_t> plain = paint(false);
    check(hd3d::current() == nullptr, "no frame without capture");
    const std::vector<std::uint32_t> captured = paint(true);
    check(plain == captured, "capture leaves the screen image as it is");

    std::shared_ptr<const hd3d::Frame> f = hd3d::current();
    check(f != nullptr, "a frame for a paint with 3D");
    if (f == nullptr) return 1;
    check(f->width == 64 && f->height == 48, "frame size");
    check(f->base.size() == 64u * 48u && (f->base[0] & 0xffffffu) == 0x102030u && (f->base[30 * 64 + 30] & 0xffffffu) == 0x102030u,
          "base: the screen before the flush");
    check(f->flushes.size() == 1, "one flush");
    if (f->flushes.size() != 1) return 1;
    const hd3d::Flush& fl = f->flushes[0];
    check(fl.clipX == 3 && fl.clipY == 4 && fl.clipW == 61 && fl.clipH == 36, "clip in screen pixels, inside the screen");
    check(fl.vertices.size() == 6 && fl.batches.size() == 1 && fl.batches[0].count == 6 && fl.batches[0].texture == -1 && fl.batches[0].blend == 0,
          "two untextured opaque triangles in one batch");
    if (!fl.vertices.empty()) {
        check(fl.vertices[0].x == 11.0f && fl.vertices[0].y == 0.0f, "vertices translated into screen pixels");
        check(fl.vertices[0].color == 0x00ff00u && fl.vertices[0].z >= 1.0f, "colour and depth");
    }
    check(fl.aboveX0 == 20 && fl.aboveY0 == 10 && fl.aboveX1 == 24 && fl.aboveY1 == 15, "above: the bounds of what the 2D changed");
    check(fl.above.size() == 4u * 5u && fl.above[0] == 0xffff0000u, "above: the changed pixels, opaque");

    // a paint without 3D drops the frame: the host shows the screen image
    Ref<Image> screen = Image::createImage(64, 48);
    Ref<Graphics> g = screen->getGraphics();
    hd3d::beginPaint(g.get());
    g->fillRect(0, 0, 8, 8);
    hd3d::endPaint(*screen.get());
    check(hd3d::current() == nullptr, "a paint without 3D has no frame");
    check(hd3d::used(), "3D was used");
    hd3d::setEnabled(false);

    if (g_failures == 0) std::printf("hd3d capture: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
