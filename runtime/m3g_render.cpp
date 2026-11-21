// M3G software renderer behind Graphics3D (m3g.h). Nothing here changes a value the game can read
// back, so this file has no Java counterpart: the oracle's Graphics3D only checks arguments.
//
// Pipeline: a render call collects its submeshes (scene graph traversal with composite transforms,
// rendering-enable, alpha factors and scopes), sorts them by appearance layer (opaque before blended
// within a layer), then per submesh: positions to clip space, per-vertex lighting (Material and the
// lights: the world's own for render(World), else addLight's), fog, near-plane clipping, culling,
// and a perspective-correct rasteriser with two texture units, the alpha threshold, a depth buffer
// (LEQUAL) and the CompositingMode blend. Matrices are row-major and multiply column vectors.
#include "m3g.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace j2me {
namespace m3g {

// J2PK_M3G_STATS: per bindTarget, counts printed to stderr (diagnostics)
struct Stats { long calls, draws, tris, culled, clipped, frags, depthFail, alphaFail, written, noPos; };
Stats g_stats{};
bool statsOn() { static const bool on = std::getenv("J2PK_M3G_STATS") != nullptr; return on; }

struct RenderState {
    std::uint32_t* px = nullptr;  // the target's pixels (an lcdui Image or an Image2D)
    int width = 0, height = 0;
    int clipX0 = 0, clipY0 = 0, clipX1 = 0, clipY1 = 0;  // absolute
    int ox = 0, oy = 0;                                   // the Graphics translation
    bool lcdui = false;                                   // an lcdui target: pixels stay opaque
    std::vector<float> depth;
    // pixels written by the current render call (absolute), for recordPixels
    int dirtyX0 = 0, dirtyY0 = 0, dirtyX1 = 0, dirtyY1 = 0;
};

namespace {
const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

void mul(const float* a, const float* b, float* out) {
    float r[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
    std::memcpy(out, r, sizeof r);
}
void apply(const float* m, const float* v, float* out) {
    for (int r = 0; r < 4; ++r) out[r] = m[r * 4] * v[0] + m[r * 4 + 1] * v[1] + m[r * 4 + 2] * v[2] + m[r * 4 + 3] * v[3];
}
bool invert(const float* m, float* out) {
    double a[16], r[16] = {};
    for (int i = 0; i < 16; ++i) a[i] = m[i];
    for (int i = 0; i < 4; ++i) r[i * 5] = 1;
    for (int c = 0; c < 4; ++c) {
        int p = c;
        for (int i = c + 1; i < 4; ++i) if (std::fabs(a[i * 4 + c]) > std::fabs(a[p * 4 + c])) p = i;
        if (a[p * 4 + c] == 0) return false;
        for (int k = 0; k < 4; ++k) { std::swap(a[c * 4 + k], a[p * 4 + k]); std::swap(r[c * 4 + k], r[p * 4 + k]); }
        const double d = a[c * 4 + c];
        for (int k = 0; k < 4; ++k) { a[c * 4 + k] /= d; r[c * 4 + k] /= d; }
        for (int i = 0; i < 4; ++i) {
            if (i == c) continue;
            const double f = a[i * 4 + c];
            for (int k = 0; k < 4; ++k) { a[i * 4 + k] -= f * a[c * 4 + k]; r[i * 4 + k] -= f * r[c * 4 + k]; }
        }
    }
    for (int i = 0; i < 16; ++i) out[i] = static_cast<float>(r[i]);
    return true;
}
struct V3 {
    float x = 0, y = 0, z = 0;
};
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 normalize(V3 v) {
    const float l = std::sqrt(dot(v, v));
    return l > 0 ? V3{v.x / l, v.y / l, v.z / l} : v;
}
V3 point(const float* m, float x, float y, float z) {
    const float in[4] = {x, y, z, 1};
    float o[4];
    apply(m, in, o);
    return {o[0], o[1], o[2]};
}
V3 direction(const float* m, float x, float y, float z) {
    const float in[4] = {x, y, z, 0};
    float o[4];
    apply(m, in, o);
    return {o[0], o[1], o[2]};
}

// a node's transform to world space: the composites from the root down to it
void nodeToWorld(const Node* n, float* out) {
    std::memcpy(out, kIdentity, sizeof kIdentity);
    for (const Node* p = n; p != nullptr; p = p->parent) {
        float c[16];
        p->composite(c);
        mul(c, out, out);
    }
}

void projection(const Camera& c, const RenderState& s, float* p) {
    std::memcpy(p, kIdentity, sizeof kIdentity);
    if (c.projection == Camera::PERSPECTIVE) {
        const float f = 1.0f / std::tan(c.fovy * 3.14159265f / 360.0f), n = c.nearZ, fz = c.farZ;
        std::memset(p, 0, 16 * sizeof(float));
        p[0] = f / c.aspect; p[5] = f;
        p[10] = (n + fz) / (n - fz); p[11] = 2 * n * fz / (n - fz);
        p[14] = -1;
    } else if (c.projection == Camera::PARALLEL) {
        const float h = c.fovy, n = c.nearZ, fz = c.farZ;
        p[0] = 2.0f / (h * c.aspect); p[5] = 2.0f / h;
        p[10] = fz != n ? -2.0f / (fz - n) : 0; p[11] = fz != n ? -(fz + n) / (fz - n) : 0;
    } else {
        std::memcpy(p, c.generic->m, sizeof kIdentity);
    }
    (void)s;
}

struct LightRef {
    const Light* light;
    float m[16];
};
struct Draw {
    VertexBuffer* vb;
    IndexBuffer* ib;
    Appearance* ap;
    float world[16];
    float alpha;
    jint scope;
};
struct Frame {
    float view[16], proj[16];
    V3 eye;
    std::vector<LightRef> lights;
    std::vector<Draw> draws;
    float viewport[4];  // absolute x, y, w, h
    float depthNear, depthFar;
};

void collect(Frame& f, Node& n, const float* parent, float alpha, jint cameraScope) {
    if (!n.rendering) return;
    float world[16], c[16];
    n.composite(c);
    mul(parent, c, world);
    alpha *= n.alpha;
    if (auto* m = dynamic_cast<Mesh*>(&n)) {
        if ((m->scope & cameraScope) != 0 && m->vertices != nullptr)
            for (std::size_t i = 0; i < m->submeshes.size(); ++i)
                if (m->appearances[i] != nullptr) {
                    Draw d{m->vertices.get(), m->submeshes[i].get(), m->appearances[i].get(), {}, alpha, m->scope};
                    std::memcpy(d.world, world, sizeof world);
                    f.draws.push_back(d);
                }
    }
    if (auto* g = dynamic_cast<Group*>(&n))
        for (auto& child : g->children) collect(f, *child.get(), world, alpha, cameraScope);
}
void collectLights(Frame& f, Node& n, const float* parent) {
    if (!n.rendering) return;
    float world[16], c[16];
    n.composite(c);
    mul(parent, c, world);
    if (auto* l = dynamic_cast<Light*>(&n)) {
        LightRef r{l, {}};
        std::memcpy(r.m, world, sizeof world);
        f.lights.push_back(r);
    }
    if (auto* g = dynamic_cast<Group*>(&n))
        for (auto& child : g->children) collectLights(f, *child.get(), world);
}

bool blended(const Appearance& a) {
    return a.compositing != nullptr && a.compositing->blending != CompositingMode::REPLACE;
}

// ---------------------------------------------------------------- per-vertex work

constexpr int kAttrs = 9;  // r g b a, s0 t0, s1 t1, fog
struct ClipVertex {
    float c[4];       // clip space
    float a[kAttrs];
};
struct ScreenVertex {
    float x, y, z, iw;
    float a[kAttrs];  // divided by w
};

float channel(std::uint32_t c, int shift) { return static_cast<float>((c >> shift) & 255u) / 255.0f; }

void lightVertex(const Frame& f, const Material& mat, jint scope, V3 p, V3 n, const float* vertexColor, float* out) {
    const bool track = mat.tracking;
    const float amb[3] = {track ? vertexColor[0] : channel(mat.ambient, 16), track ? vertexColor[1] : channel(mat.ambient, 8),
                          track ? vertexColor[2] : channel(mat.ambient, 0)};
    const float dif[3] = {track ? vertexColor[0] : channel(mat.diffuse, 16), track ? vertexColor[1] : channel(mat.diffuse, 8),
                          track ? vertexColor[2] : channel(mat.diffuse, 0)};
    const float spe[3] = {channel(mat.specular, 16), channel(mat.specular, 8), channel(mat.specular, 0)};
    float r[3] = {channel(mat.emissive, 16), channel(mat.emissive, 8), channel(mat.emissive, 0)};
    const V3 toEye = normalize(f.eye - p);
    for (const LightRef& lr : f.lights) {
        const Light& l = *lr.light;
        if ((l.scope & scope) == 0) continue;
        const float lc[3] = {channel(static_cast<std::uint32_t>(l.color), 16) * l.intensity, channel(static_cast<std::uint32_t>(l.color), 8) * l.intensity,
                             channel(static_cast<std::uint32_t>(l.color), 0) * l.intensity};
        if (l.mode == Light::AMBIENT) {
            for (int k = 0; k < 3; ++k) r[k] += amb[k] * lc[k];
            continue;
        }
        V3 L;
        float att = 1;
        if (l.mode == Light::DIRECTIONAL) {
            L = normalize(direction(lr.m, 0, 0, 1));
        } else {
            const V3 d = point(lr.m, 0, 0, 0) - p;
            const float dist = std::sqrt(dot(d, d));
            L = normalize(d);
            const float den = l.c + l.l * dist + l.q * dist * dist;
            att = den > 0 ? 1.0f / den : 1.0f;
            if (l.mode == Light::SPOT) {
                const float cosA = dot(V3{-L.x, -L.y, -L.z}, normalize(direction(lr.m, 0, 0, -1)));
                if (cosA < std::cos(l.spotAngle * 3.14159265f / 180.0f)) continue;
                att *= std::pow(std::max(0.0f, cosA), l.spotExponent);
            }
        }
        const float nl = dot(n, L);
        if (nl <= 0) continue;
        float sp = 0;
        if (mat.shininess > 0 || mat.specular != 0) {
            const float nh = dot(n, normalize(L + toEye));
            sp = nh > 0 ? std::pow(nh, mat.shininess) : 0;
        }
        for (int k = 0; k < 3; ++k) r[k] += att * lc[k] * (dif[k] * nl + spe[k] * sp);
    }
    for (int k = 0; k < 3; ++k) out[k] = std::clamp(r[k], 0.0f, 1.0f);
    out[3] = track ? vertexColor[3] : channel(static_cast<std::uint32_t>(mat.diffuse), 24);
}

// ---------------------------------------------------------------- textures and fragments

struct TexUnit {
    const Texture2D* tex = nullptr;
    const Image2D* img = nullptr;
};

void sample(const TexUnit& u, float s, float t, float* out) {
    const Image2D& img = *u.img;
    const int w = img.width, h = img.height;
    int x = static_cast<int>(std::floor(s * static_cast<float>(w)));
    int y = static_cast<int>(std::floor(t * static_cast<float>(h)));
    if (u.tex->wrapS == Texture2D::WRAP_REPEAT) x = ((x % w) + w) % w;
    else x = std::clamp(x, 0, w - 1);
    if (u.tex->wrapT == Texture2D::WRAP_REPEAT) y = ((y % h) + h) % h;
    else y = std::clamp(y, 0, h - 1);
    const std::uint32_t p = img.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
    out[0] = channel(p, 16); out[1] = channel(p, 8); out[2] = channel(p, 0); out[3] = channel(p, 24);
}

void textureBlend(const TexUnit& u, const float* t, float* c) {
    const jint fmt = u.img->format;
    const bool hasColor = fmt != Image2D::ALPHA, hasAlpha = fmt == Image2D::ALPHA || fmt == Image2D::LUMINANCE_ALPHA || fmt == Image2D::RGBA;
    switch (u.tex->blending) {
        case Texture2D::FUNC_REPLACE:
            if (hasColor) for (int k = 0; k < 3; ++k) c[k] = t[k];
            if (hasAlpha) c[3] = t[3];
            break;
        case Texture2D::FUNC_DECAL:
            if (hasColor) for (int k = 0; k < 3; ++k) c[k] = c[k] * (1 - t[3]) + t[k] * t[3];
            break;
        case Texture2D::FUNC_BLEND: {
            const float bc[3] = {channel(static_cast<std::uint32_t>(u.tex->blendColor), 16), channel(static_cast<std::uint32_t>(u.tex->blendColor), 8),
                                 channel(static_cast<std::uint32_t>(u.tex->blendColor), 0)};
            if (hasColor) for (int k = 0; k < 3; ++k) c[k] = c[k] * (1 - t[k]) + bc[k] * t[k];
            if (hasAlpha) c[3] *= t[3];
            break;
        }
        case Texture2D::FUNC_ADD:
            if (hasColor) for (int k = 0; k < 3; ++k) c[k] = std::min(1.0f, c[k] + t[k]);
            if (hasAlpha) c[3] *= t[3];
            break;
        default:  // MODULATE
            if (hasColor) for (int k = 0; k < 3; ++k) c[k] *= t[k];
            if (hasAlpha) c[3] *= t[3];
            break;
    }
}

struct DrawState {
    const Appearance* ap;
    TexUnit units[Appearance::TEXTURE_UNITS];
    jint blending = CompositingMode::REPLACE;
    float threshold = 0;
    bool depthTest = true, depthWrite = true, colorWrite = true, alphaWrite = true;
    bool fog = false;
    float fogColor[3] = {};
};

std::uint8_t byte(float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

void fragment(RenderState& s, const DrawState& d, int x, int y, float z, const float* attrs) {
    const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(s.width) + static_cast<std::size_t>(x);
    ++g_stats.frags;
    if (d.depthTest && !s.depth.empty() && z > s.depth[at]) { ++g_stats.depthFail; return; }
    float c[4] = {attrs[0], attrs[1], attrs[2], attrs[3]};
    for (int u = 0; u < Appearance::TEXTURE_UNITS; ++u) {
        if (d.units[u].img == nullptr) continue;
        float t[4];
        sample(d.units[u], attrs[4 + u * 2], attrs[5 + u * 2], t);
        textureBlend(d.units[u], t, c);
    }
    if (d.fog) {
        const float k = std::clamp(attrs[8], 0.0f, 1.0f);
        for (int i = 0; i < 3; ++i) c[i] = c[i] * k + d.fogColor[i] * (1 - k);
    }
    if (c[3] < d.threshold) { ++g_stats.alphaFail; return; }
    ++g_stats.written;
    if (d.depthWrite && !s.depth.empty()) s.depth[at] = z;
    if (!d.colorWrite) return;
    std::uint32_t& dst = s.px[at];
    const float dc[4] = {channel(dst, 16), channel(dst, 8), channel(dst, 0), channel(dst, 24)};
    float o[4];
    switch (d.blending) {
        case CompositingMode::ALPHA:
            for (int k = 0; k < 3; ++k) o[k] = c[k] * c[3] + dc[k] * (1 - c[3]);
            o[3] = c[3] + dc[3] * (1 - c[3]);
            break;
        case CompositingMode::ALPHA_ADD:
            for (int k = 0; k < 3; ++k) o[k] = dc[k] + c[k] * c[3];
            o[3] = dc[3];
            break;
        case CompositingMode::MODULATE:
            for (int k = 0; k < 4; ++k) o[k] = c[k] * dc[k];
            break;
        case CompositingMode::MODULATE_X2:
            for (int k = 0; k < 4; ++k) o[k] = 2 * c[k] * dc[k];
            break;
        default:
            std::memcpy(o, c, sizeof o);
            break;
    }
    const std::uint32_t a = s.lcdui ? 255u : (d.alphaWrite ? byte(o[3]) : (dst >> 24));
    dst = (a << 24) | (static_cast<std::uint32_t>(byte(o[0])) << 16) | (static_cast<std::uint32_t>(byte(o[1])) << 8) | byte(o[2]);
    s.dirtyX0 = std::min(s.dirtyX0, x); s.dirtyY0 = std::min(s.dirtyY0, y);
    s.dirtyX1 = std::max(s.dirtyX1, x + 1); s.dirtyY1 = std::max(s.dirtyY1, y + 1);
}

// the drawable rectangle: the viewport within the target's clip
void bounds(const RenderState& s, const Frame& f, int& x0, int& y0, int& x1, int& y1) {
    x0 = std::max({s.clipX0, static_cast<int>(f.viewport[0]), 0});
    y0 = std::max({s.clipY0, static_cast<int>(f.viewport[1]), 0});
    x1 = std::min({s.clipX1, static_cast<int>(f.viewport[0] + f.viewport[2]), s.width});
    y1 = std::min({s.clipY1, static_cast<int>(f.viewport[1] + f.viewport[3]), s.height});
}

void raster(RenderState& s, const Frame& f, const DrawState& d, const ScreenVertex* v) {
    const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
    if (std::fabs(area) < 1e-8f) return;
    int bx0, by0, bx1, by1;
    bounds(s, f, bx0, by0, bx1, by1);
    const int minX = std::max(bx0, static_cast<int>(std::floor(std::min({v[0].x, v[1].x, v[2].x}))));
    const int maxX = std::min(bx1 - 1, static_cast<int>(std::ceil(std::max({v[0].x, v[1].x, v[2].x}))));
    const int minY = std::max(by0, static_cast<int>(std::floor(std::min({v[0].y, v[1].y, v[2].y}))));
    const int maxY = std::min(by1 - 1, static_cast<int>(std::ceil(std::max({v[0].y, v[1].y, v[2].y}))));
    if (minX > maxX || minY > maxY) return;
    const float inv = 1.0f / area;
    float attrs[kAttrs];
    for (int y = minY; y <= maxY; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            const float pxf = static_cast<float>(x) + 0.5f;
            const float w0 = ((v[1].x - pxf) * (v[2].y - py) - (v[1].y - py) * (v[2].x - pxf)) * inv;
            const float w1 = ((v[2].x - pxf) * (v[0].y - py) - (v[2].y - py) * (v[0].x - pxf)) * inv;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            const float z = w0 * v[0].z + w1 * v[1].z + w2 * v[2].z;
            if (z < f.depthNear - 1e-6f || z > f.depthFar + 1e-6f) continue;
            const float iw = w0 * v[0].iw + w1 * v[1].iw + w2 * v[2].iw;
            if (iw <= 0) continue;
            const float w = 1.0f / iw;
            for (int k = 0; k < kAttrs; ++k) attrs[k] = (w0 * v[0].a[k] + w1 * v[1].a[k] + w2 * v[2].a[k]) * w;
            fragment(s, d, x, y, z, attrs);
        }
    }
}

// near-plane clipping (z >= -w) in clip space, then the viewport, culling and the rasteriser
void triangle(RenderState& s, const Frame& f, const DrawState& d, const ClipVertex& a, const ClipVertex& b, const ClipVertex& c,
              jint culling, jint winding) {
    ClipVertex in[3] = {a, b, c}, poly[4];
    int n = 0;
    const auto dist = [](const ClipVertex& v) { return v.c[2] + v.c[3]; };
    for (int i = 0; i < 3; ++i) {
        const ClipVertex& p = in[i];
        const ClipVertex& q = in[(i + 1) % 3];
        const float dp = dist(p), dq = dist(q);
        if (dp >= 0) poly[n++] = p;
        if ((dp >= 0) != (dq >= 0)) {
            const float t = dp / (dp - dq);
            ClipVertex r;
            for (int k = 0; k < 4; ++k) r.c[k] = p.c[k] + (q.c[k] - p.c[k]) * t;
            for (int k = 0; k < kAttrs; ++k) r.a[k] = p.a[k] + (q.a[k] - p.a[k]) * t;
            poly[n++] = r;
        }
    }
    ++g_stats.tris;
    if (n < 3) { ++g_stats.clipped; return; }
    ScreenVertex sv[4];
    for (int i = 0; i < n; ++i) {
        const float w = poly[i].c[3];
        if (w <= 1e-6f) return;
        const float iw = 1.0f / w;
        const float nx = poly[i].c[0] * iw, ny = poly[i].c[1] * iw, nz = poly[i].c[2] * iw;
        sv[i].x = f.viewport[0] + (nx + 1) * 0.5f * f.viewport[2];
        sv[i].y = f.viewport[1] + (1 - ny) * 0.5f * f.viewport[3];
        sv[i].z = f.depthNear + (nz + 1) * 0.5f * (f.depthFar - f.depthNear);
        sv[i].iw = iw;
        for (int k = 0; k < kAttrs; ++k) sv[i].a[k] = poly[i].a[k] * iw;
    }
    // facing from the screen-space winding (y down: a counter-clockwise triangle has negative area)
    const float area = (sv[1].x - sv[0].x) * (sv[2].y - sv[0].y) - (sv[1].y - sv[0].y) * (sv[2].x - sv[0].x);
    const bool ccw = area < 0;
    const bool front = winding == PolygonMode::WINDING_CCW ? ccw : !ccw;
    if ((culling == PolygonMode::CULL_BACK && !front) || (culling == PolygonMode::CULL_FRONT && front)) { ++g_stats.culled; return; }
    for (int i = 1; i + 1 < n; ++i) {
        const ScreenVertex t[3] = {sv[0], sv[i], sv[i + 1]};
        raster(s, f, d, t);
    }
}

void drawSubmesh(RenderState& s, const Frame& f, const Draw& dr) {
    const VertexBuffer& vb = *dr.vb;
    const Appearance& ap = *dr.ap;
    const VertexArray* pos = vb.positions.get();
    ++g_stats.draws;
    if (pos == nullptr || pos->components < 3 || dr.ib->triangles.empty()) { ++g_stats.noPos; return; }
    const std::size_t count = static_cast<std::size_t>(pos->count);

    DrawState d;
    d.ap = &ap;
    if (ap.compositing != nullptr) {
        const CompositingMode& cm = *ap.compositing;
        d.blending = cm.blending; d.threshold = cm.threshold;
        d.depthTest = cm.depthTest; d.depthWrite = cm.depthWrite; d.colorWrite = cm.colorWrite; d.alphaWrite = cm.alphaWrite;
    }
    float texMatrix[Appearance::TEXTURE_UNITS][16];
    for (int u = 0; u < Appearance::TEXTURE_UNITS; ++u) {
        const Texture2D* t = ap.textures[u].get();
        if (t == nullptr || vb.texCoords[u] == nullptr || t->image == nullptr || t->image->pixels.empty()) continue;
        d.units[u].tex = t;
        d.units[u].img = t->image.get();
        t->composite(texMatrix[u]);
    }
    const Fog* fog = ap.fog.get();
    if (fog != nullptr) {
        d.fog = true;
        d.fogColor[0] = channel(static_cast<std::uint32_t>(fog->color), 16);
        d.fogColor[1] = channel(static_cast<std::uint32_t>(fog->color), 8);
        d.fogColor[2] = channel(static_cast<std::uint32_t>(fog->color), 0);
    }
    const jint culling = ap.polygon != nullptr ? ap.polygon->culling : PolygonMode::CULL_BACK;
    const jint winding = ap.polygon != nullptr ? ap.polygon->winding : PolygonMode::WINDING_CCW;

    float modelView[16], mvp[16];
    mul(f.view, dr.world, modelView);
    mul(f.proj, modelView, mvp);
    const std::uint32_t def = static_cast<std::uint32_t>(vb.defaultColor);
    const VertexArray* colors = vb.colors.get();
    const VertexArray* normals = vb.normals.get();
    const Material* mat = ap.material.get();

    std::vector<ClipVertex> cv(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::int16_t* pv = &pos->values[i * static_cast<std::size_t>(pos->components)];
        const float local[4] = {pv[0] * vb.posScale + vb.posBias[0], pv[1] * vb.posScale + vb.posBias[1], pv[2] * vb.posScale + vb.posBias[2], 1};
        ClipVertex& o = cv[i];
        apply(mvp, local, o.c);
        float col[4] = {channel(def, 16), channel(def, 8), channel(def, 0), channel(def, 24)};
        if (colors != nullptr && i < static_cast<std::size_t>(colors->count)) {
            const std::int16_t* c = &colors->values[i * static_cast<std::size_t>(colors->components)];
            for (int k = 0; k < colors->components; ++k) col[k] = static_cast<float>(c[k] & 255) / 255.0f;
            if (colors->components == 3) col[3] = 1;
        }
        if (mat != nullptr && normals != nullptr && i < static_cast<std::size_t>(normals->count)) {
            const std::int16_t* nv = &normals->values[i * 3];
            const V3 wp = point(dr.world, local[0], local[1], local[2]);
            const V3 wn = normalize(direction(dr.world, nv[0], nv[1], nv[2]));
            float lit[4];
            lightVertex(f, *mat, dr.scope, wp, wn, col, lit);
            std::memcpy(col, lit, sizeof lit);
        }
        col[3] *= dr.alpha;
        std::memcpy(o.a, col, sizeof col);
        for (int u = 0; u < Appearance::TEXTURE_UNITS; ++u) {
            o.a[4 + u * 2] = o.a[5 + u * 2] = 0;
            const VertexArray* tc = vb.texCoords[u].get();
            if (d.units[u].img == nullptr || i >= static_cast<std::size_t>(tc->count)) continue;
            const std::int16_t* t = &tc->values[i * static_cast<std::size_t>(tc->components)];
            const float st[4] = {t[0] * vb.texScale[u] + vb.texBias[u][0], t[1] * vb.texScale[u] + vb.texBias[u][1],
                                 tc->components > 2 ? t[2] * vb.texScale[u] + vb.texBias[u][2] : 0, 1};
            float r[4];
            apply(texMatrix[u], st, r);
            const float q = r[3] != 0 ? r[3] : 1;
            o.a[4 + u * 2] = r[0] / q;
            o.a[5 + u * 2] = r[1] / q;
        }
        o.a[8] = 1;
        if (fog != nullptr) {
            float eye[4];
            apply(modelView, local, eye);
            const float z = -eye[2];
            o.a[8] = fog->mode == Fog::LINEAR ? (fog->farZ != fog->nearZ ? (fog->farZ - z) / (fog->farZ - fog->nearZ) : 1)
                                              : std::exp(-fog->density * z);
        }
    }
    const auto& tri = dr.ib->triangles;
    for (std::size_t k = 0; k + 2 < tri.size(); k += 3) {
        if (tri[k] >= count || tri[k + 1] >= count || tri[k + 2] >= count) continue;
        triangle(s, f, d, cv[tri[k]], cv[tri[k + 1]], cv[tri[k + 2]], culling, winding);
    }
}

// the camera and viewport for a render call; false when there is nothing to draw with
bool begin(Graphics3D& g, Frame& f, const Camera* camera, const float* cameraToWorld) {
    if (g.state == nullptr || g.state->px == nullptr || camera == nullptr) return false;
    RenderState& s = *g.state;
    if (!invert(cameraToWorld, f.view)) return false;
    projection(*camera, s, f.proj);
    f.eye = point(cameraToWorld, 0, 0, 0);
    f.viewport[0] = static_cast<float>(g.viewX + s.ox);
    f.viewport[1] = static_cast<float>(g.viewY + s.oy);
    f.viewport[2] = static_cast<float>(g.viewW);
    f.viewport[3] = static_cast<float>(g.viewH);
    f.depthNear = g.depthNear;
    f.depthFar = g.depthFar;
    s.dirtyX0 = s.width; s.dirtyY0 = s.height; s.dirtyX1 = 0; s.dirtyY1 = 0;
    return true;
}

void finish(Graphics3D& g) {
    RenderState& s = *g.state;
    if (s.lcdui && s.dirtyX1 > s.dirtyX0 && s.dirtyY1 > s.dirtyY0)
        if (auto* gr = dynamic_cast<Graphics*>(g.target.get())) recordPixels(*gr, s.dirtyX0, s.dirtyY0, s.dirtyX1 - s.dirtyX0, s.dirtyY1 - s.dirtyY0);
}

void drawAll(Graphics3D& g, Frame& f) {
    std::stable_sort(f.draws.begin(), f.draws.end(), [](const Draw& a, const Draw& b) {
        if (a.ap->layer != b.ap->layer) return a.ap->layer < b.ap->layer;
        return !blended(*a.ap) && blended(*b.ap);
    });
    for (const Draw& d : f.draws) drawSubmesh(*g.state, f, d);
    finish(g);
}
} // namespace

void renderBegin(Graphics3D& g) {
    auto s = std::make_shared<RenderState>();
    if (auto* gr = dynamic_cast<Graphics*>(g.target.get())) {
        if (gr->target != nullptr) {
            s->px = gr->target->pixels.data();
            s->width = gr->target->width;
            s->height = gr->target->height;
        }
        s->clipX0 = gr->clipX; s->clipY0 = gr->clipY;
        s->clipX1 = gr->clipX + gr->clipW; s->clipY1 = gr->clipY + gr->clipH;
        s->ox = gr->tx; s->oy = gr->ty;
        s->lcdui = true;
        g.viewX = gr->clipX - gr->tx; g.viewY = gr->clipY - gr->ty; g.viewW = gr->clipW; g.viewH = gr->clipH;
    } else if (auto* img = dynamic_cast<Image2D*>(g.target.get())) {
        s->px = img->pixels.empty() ? nullptr : img->pixels.data();
        s->width = img->width; s->height = img->height;
        s->clipX0 = 0; s->clipY0 = 0; s->clipX1 = img->width; s->clipY1 = img->height;
        g.viewX = 0; g.viewY = 0; g.viewW = img->width; g.viewH = img->height;
    }
    if (s->px != nullptr && g.depthBuffer)
        s->depth.assign(static_cast<std::size_t>(s->width) * static_cast<std::size_t>(s->height), 1.0f);
    g.state = s;
}

void renderEnd(Graphics3D& g) {
    if (statsOn()) {
        const Stats& k = g_stats;
        std::fprintf(stderr, "m3g: calls %ld draws %ld nopos %ld tris %ld clipped %ld culled %ld frags %ld depthfail %ld alphafail %ld written %ld\n",
                     k.calls, k.draws, k.noPos, k.tris, k.clipped, k.culled, k.frags, k.depthFail, k.alphaFail, k.written);
        g_stats = Stats{};
    }
    g.state.reset();
}

void renderClear(Graphics3D& g, const Background* b) {
    if (g.state == nullptr || g.state->px == nullptr) return;
    RenderState& s = *g.state;
    Frame f;
    f.viewport[0] = static_cast<float>(g.viewX + s.ox);
    f.viewport[1] = static_cast<float>(g.viewY + s.oy);
    f.viewport[2] = static_cast<float>(g.viewW);
    f.viewport[3] = static_cast<float>(g.viewH);
    int x0, y0, x1, y1;
    bounds(s, f, x0, y0, x1, y1);
    if (x0 >= x1 || y0 >= y1) return;
    const bool colorClear = b == nullptr || b->colorClear, depthClear = b == nullptr || b->depthClear;
    const std::uint32_t color = b == nullptr ? 0u : static_cast<std::uint32_t>(b->color);
    const Image2D* img = b != nullptr && b->image != nullptr && !b->image->pixels.empty() ? b->image.get() : nullptr;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(s.width) + static_cast<std::size_t>(x);
            if (depthClear && !s.depth.empty()) s.depth[at] = 1.0f;
            if (!colorClear) continue;
            std::uint32_t c = color;
            if (img != nullptr && b->cw > 0 && b->ch > 0) {
                // the crop rectangle scaled over the viewport
                int ix = b->cx + static_cast<int>((static_cast<float>(x) - f.viewport[0] + 0.5f) * static_cast<float>(b->cw) / f.viewport[2]);
                int iy = b->cy + static_cast<int>((static_cast<float>(y) - f.viewport[1] + 0.5f) * static_cast<float>(b->ch) / f.viewport[3]);
                bool inside = true;
                if (b->modeX == Background::REPEAT) ix = ((ix % img->width) + img->width) % img->width;
                else inside = ix >= 0 && ix < img->width;
                if (b->modeY == Background::REPEAT) iy = ((iy % img->height) + img->height) % img->height;
                else inside = inside && iy >= 0 && iy < img->height;
                if (inside) {
                    const std::uint32_t p = img->pixels[static_cast<std::size_t>(iy) * static_cast<std::size_t>(img->width) + static_cast<std::size_t>(ix)];
                    c = img->format == Image2D::RGB ? (p | 0xFF000000u) : p;
                }
            }
            s.px[at] = s.lcdui ? (c | 0xFF000000u) : c;
        }
    if (colorClear && s.lcdui)
        if (auto* gr = dynamic_cast<Graphics*>(g.target.get())) recordPixels(*gr, x0, y0, x1 - x0, y1 - y0);
}

void renderNode(Graphics3D& g, Node& n, const float* world) {
    ++g_stats.calls;
    Frame f;
    const Camera* camera = g.camera.get();
    float cameraToWorld[16];
    if (auto* w = dynamic_cast<World*>(&n)) {
        // render(World): the world's active camera and its own lights
        camera = w->camera.get();
        if (camera == nullptr) return;
        nodeToWorld(camera, cameraToWorld);
        collectLights(f, n, kIdentity);
    } else {
        std::memcpy(cameraToWorld, g.cameraTransform != nullptr ? g.cameraTransform->m : kIdentity, sizeof cameraToWorld);
        for (auto& l : g.lights) {
            LightRef r{l.first.get(), {}};
            std::memcpy(r.m, l.second->m, sizeof r.m);
            f.lights.push_back(r);
        }
    }
    if (!begin(g, f, camera, cameraToWorld)) {
        if (statsOn()) std::fprintf(stderr, "m3g: begin failed: state %d px %d camera %d\n", g.state != nullptr, g.state != nullptr && g.state->px != nullptr, camera != nullptr);
        return;
    }
    collect(f, n, world, 1.0f, camera->scope);
    if (statsOn() && f.draws.empty()) {
        const Mesh* m = dynamic_cast<Mesh*>(&n);
        std::fprintf(stderr, "m3g: no draws: rendering %d mesh %d scope %d/%d vertices %d submeshes %d\n", n.rendering, m != nullptr,
                     m ? m->scope : -1, camera->scope, m && m->vertices != nullptr, m ? static_cast<int>(m->submeshes.size()) : -1);
    }
    drawAll(g, f);
}

void renderImmediate(Graphics3D& g, VertexBuffer& v, IndexBuffer& i, Appearance& a, const float* world) {
    Frame f;
    const float* cameraToWorld = g.cameraTransform != nullptr ? g.cameraTransform->m : kIdentity;
    for (auto& l : g.lights) {
        LightRef r{l.first.get(), {}};
        std::memcpy(r.m, l.second->m, sizeof r.m);
        f.lights.push_back(r);
    }
    if (!begin(g, f, g.camera.get(), cameraToWorld)) return;
    Draw d{&v, &i, &a, {}, 1.0f, -1};
    std::memcpy(d.world, world, sizeof d.world);
    f.draws.push_back(d);
    drawAll(g, f);
}

} // namespace m3g
} // namespace j2me
