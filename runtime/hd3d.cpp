// HD 3D capture (hd3d.h): the screen's 3D flushes as triangles, and the 2D drawn between them.
#include "hd3d.h"

#include "jrt.h"
#include "midp.h"

#include <algorithm>
#include <map>

namespace j2me::hd3d {

struct Frame::Hold {
    std::vector<Ref<Object>> refs;
    std::map<const Object*, int> index;
};

namespace {
bool g_enabled = false;
bool g_used = false;
Graphics* g_screen = nullptr;          // the paint being captured
std::shared_ptr<Frame> g_work;         // its frame, once a flush reached the screen
std::shared_ptr<const Frame> g_current;
std::vector<std::uint32_t> g_after;    // the screen's pixels after the last flush
std::uint64_t g_serial = 0;

// The pixels that differ between after (the screen when the flush ended) and now: the 2D drawn since.
void computeAbove(Flush& f, const std::vector<std::uint32_t>& after, const std::vector<std::uint32_t>& now, int width, int height) {
    f.above.clear();
    if (after.size() != now.size()) return;
    int x0 = width, y0 = height, x1 = 0, y1 = 0;
    for (int y = 0; y < height; ++y) {
        const std::uint32_t* a = after.data() + static_cast<std::size_t>(y) * width;
        const std::uint32_t* n = now.data() + static_cast<std::size_t>(y) * width;
        int first = -1, last = -1;
        for (int x = 0; x < width; ++x)
            if (a[x] != n[x]) {
                if (first < 0) first = x;
                last = x;
            }
        if (first < 0) continue;
        x0 = std::min(x0, first);
        x1 = std::max(x1, last + 1);
        y0 = std::min(y0, y);
        y1 = y + 1;
    }
    if (x1 <= x0 || y1 <= y0) return;
    const int w = x1 - x0;
    f.aboveX0 = x0, f.aboveY0 = y0, f.aboveX1 = x1, f.aboveY1 = y1;
    f.above.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(y1 - y0), 0u);
    for (int y = y0; y < y1; ++y) {
        const std::size_t row = static_cast<std::size_t>(y) * width;
        std::uint32_t* out = f.above.data() + static_cast<std::size_t>(y - y0) * w;
        for (int x = x0; x < x1; ++x)
            if (after[row + x] != now[row + x]) out[x - x0] = now[row + x] | 0xff000000u;
    }
}
} // namespace

void setEnabled(bool on) {
    g_enabled = on;
    if (!on) {
        g_current.reset();
        g_work.reset();
        g_screen = nullptr;
    }
}
bool enabled() { return g_enabled; }
bool used() { return g_used; }
std::shared_ptr<const Frame> current() { return g_current; }

void beginPaint(Graphics* screen) {
    g_work.reset();
    g_screen = g_enabled ? screen : nullptr;
    if (g_screen == nullptr) g_current.reset();
}

bool capturing(const Graphics* target) {
    g_used = true; // asked for every flush that drew something, captured or not
    return g_screen != nullptr && target == g_screen;
}

Flush& beginFlush(const Image& screen, int clipX, int clipY, int clipW, int clipH) {
    g_used = true;
    if (!g_work) {
        g_work = std::make_shared<Frame>();
        g_work->width = screen.width;
        g_work->height = screen.height;
        g_work->base = screen.pixels;
        g_work->hold = std::make_shared<Frame::Hold>();
    } else {
        computeAbove(g_work->flushes.back(), g_after, screen.pixels, screen.width, screen.height);
    }
    g_work->flushes.emplace_back();
    Flush& f = g_work->flushes.back();
    const int x0 = std::max(clipX, 0), y0 = std::max(clipY, 0);
    const int x1 = std::min(clipX + clipW, screen.width), y1 = std::min(clipY + clipH, screen.height);
    f.clipX = x0;
    f.clipY = y0;
    f.clipW = std::max(0, x1 - x0);
    f.clipH = std::max(0, y1 - y0);
    return f;
}

int addTexture(Object* owner, const TextureView& view) {
    Frame::Hold& h = *g_work->hold;
    auto it = h.index.find(owner);
    if (it != h.index.end()) return it->second;
    const int i = static_cast<int>(g_work->textures.size());
    g_work->textures.push_back(view);
    h.refs.emplace_back(owner);
    h.index.emplace(owner, i);
    return i;
}

void endFlush(const Image& screen) { g_after = screen.pixels; }

void endPaint(const Image& screen) {
    if (g_screen == nullptr) return;
    g_screen = nullptr;
    if (!g_work) {
        g_current.reset(); // this paint drew no 3D: the screen image is the picture
        return;
    }
    computeAbove(g_work->flushes.back(), g_after, screen.pixels, screen.width, screen.height);
    g_work->serial = ++g_serial;
    g_current = std::move(g_work);
    g_work.reset();
}

} // namespace j2me::hd3d
