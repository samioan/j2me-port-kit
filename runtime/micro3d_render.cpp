// Mascot Capsule v3 data and drawing (micro3d.h): .mbac models, .mtra animations, BMP textures and
// a software renderer. Nothing here changes a value the game can read back (the frame counts the
// game reads are the oracle's ActionTable.walk, mirrored in parseMotion), so this file has no Java
// counterpart; the formats are documented where they are read.
#include "micro3d.h"
#include "hd3d.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace j2me {
namespace micro3d {

// ---------------------------------------------------------------- data

struct V3 {
    float x = 0, y = 0, z = 0;
};

struct Bone {
    int count = 0, parent = -1;
    float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
};

struct Poly {
    int attr = 0, n = 3, tex = 0, pattern = 0;
    int v[4] = {};
    int uv[8] = {};
};

struct Model {
    std::vector<V3> verts, normals;
    std::vector<int> boneOf;        // per vertex
    std::vector<Bone> bones;
    std::vector<Poly> polys;
};

struct Key {
    int frame;
    float x, y, z;
};
struct SegmentAnim {
    int type = 1;
    float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    std::vector<Key> t, s, r, roll;   // roll keys use x
    V3 constT;
    float constRoll = 0;
};
struct ActionData {
    int keyframes = 0;
    std::vector<SegmentAnim> segments;
    std::vector<std::pair<int, std::uint32_t>> patterns;  // (frame, pattern bits)
};
struct Motion {
    std::vector<ActionData> actions;
};

namespace {
[[noreturn]] void bad(const char* what) { throwJava("java.lang.IllegalArgumentException", what); }

struct Reader {
    const std::vector<std::uint8_t>& b;
    std::size_t p;
    void need(std::size_t n) const { if (p + n > b.size()) bad("truncated 3D data"); }
    int u8() { need(1); return b[p++]; }
    int u16() { need(2); int v = b[p] | (b[p + 1] << 8); p += 2; return v; }
    int s16() { int v = u16(); return v >= 0x8000 ? v - 0x10000 : v; }
    std::uint32_t u32() { need(4); std::uint32_t v = b[p] | (b[p + 1] << 8) | (b[p + 2] << 16) | (static_cast<std::uint32_t>(b[p + 3]) << 24); p += 4; return v; }
};

// LSB-first bit reader (the .mbac vertex, normal and polygon streams)
struct Bits {
    const std::vector<std::uint8_t>& b;
    std::size_t p;
    std::uint64_t acc = 0;
    int n = 0;
    std::uint32_t get(int k) {
        while (n < k) {
            if (p >= b.size()) bad("truncated MBAC bit stream");
            acc |= static_cast<std::uint64_t>(b[p++]) << n;
            n += 8;
        }
        const std::uint32_t v = static_cast<std::uint32_t>(acc & ((1ull << k) - 1));
        acc >>= k;
        n -= k;
        return v;
    }
    int sget(int k) {
        const std::uint32_t v = get(k);
        return (v & (1u << (k - 1))) ? static_cast<int>(v) - (1 << k) : static_cast<int>(v);
    }
    std::size_t align() { acc = 0; n = 0; return p; }
};

void mul(const float* a, const float* b, float* out) {  // out = a * b (3x4 affine)
    float r[12];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j];
        r[i * 4 + 3] += a[i * 4 + 3];
    }
    std::memcpy(out, r, sizeof r);
}
V3 apply(const float* m, const V3& v) {
    return {m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3], m[4] * v.x + m[5] * v.y + m[6] * v.z + m[7],
            m[8] * v.x + m[9] * v.y + m[10] * v.z + m[11]};
}
V3 rotate(const float* m, const V3& v) {
    return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[4] * v.x + m[5] * v.y + m[6] * v.z, m[8] * v.x + m[9] * v.y + m[10] * v.z};
}
} // namespace

// .mbac version 5 (the format set every model in Devil May Cry 3D uses: vertices 2, normals 2,
// polygons 3, bones 1):
//   "MB" u16 5, u8 formats[4], u16 vertices, triangles, quads, bones; u16 colour triangles, colour
//   quads, textures, patterns, colours; per pattern: u16 mask, u16 colour polygons, per texture
//   (u16 triangles, u16 quads); vertex stream (sections: u8 header, count = (h & 63) + 1, coordinate
//   bits {8, 10, 13, 16}[h >> 6], signed x y z); normal stream (7-bit x, 64 = an axis given by 3
//   bits, else 7-bit y and a z sign bit); polygon block (u8 attribute bits, vertex index bits,
//   texture coordinate bits, 0; triangles then quads: attribute, indices, u v per corner); bones
//   (u16 vertex count, s16 parent, 12 s16 matrix, 4096 = 1.0); a 20-byte trailer.
std::shared_ptr<Model> parseModel(const std::vector<std::uint8_t>& d) {
    auto m = std::make_shared<Model>();
    if (d.size() < 26 || d[2] != 5 || d[4] != 2 || d[5] != 2 || d[6] != 3 || d[7] != 1) {
        hostLog("micro3d: an .mbac format other than version 5 (2,2,3,1) is not drawn");
        return m;
    }
    try {
        Reader r{d, 8};
        const int nV = r.u16(), nT3 = r.u16(), nT4 = r.u16(), nB = r.u16();
        r.u16();
        r.u16();
        const int nTex = std::max(1, r.u16()), nPat = std::max(1, r.u16());
        r.u16();
        // which pattern and texture each triangle and quad belongs to, in stream order
        std::vector<std::pair<int, int>> tri, quad;
        for (int pt = 0; pt < nPat; ++pt) {
            r.u16();
            r.u16();
            for (int tx = 0; tx < nTex; ++tx) {
                const int c3 = r.u16(), c4 = r.u16();
                for (int i = 0; i < c3; ++i) tri.push_back({pt, tx});
                for (int i = 0; i < c4; ++i) quad.push_back({pt, tx});
            }
        }
        Bits bits{d, r.p};
        while (static_cast<int>(m->verts.size()) < nV) {
            const std::uint32_t h = bits.get(8);
            static const int kWidths[4] = {8, 10, 13, 16};
            const int count = static_cast<int>(h & 63) + 1;
            const int k = kWidths[(h >> 6) & 3];
            for (int i = 0; i < count; ++i) {
                V3 v;
                v.x = static_cast<float>(bits.sget(k));
                v.y = static_cast<float>(bits.sget(k));
                v.z = static_cast<float>(bits.sget(k));
                m->verts.push_back(v);
            }
        }
        m->verts.resize(static_cast<std::size_t>(nV));
        bits.align();
        for (int i = 0; i < nV; ++i) {
            V3 n;
            const std::uint32_t x = bits.get(7);
            if (x == 64) {
                static const V3 axis[8] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, 0, 1}, {0, 0, 1}};
                n = axis[bits.get(3)];
            } else {
                n.x = static_cast<float>((x & 64) ? static_cast<int>(x) - 128 : static_cast<int>(x)) / 64.0f;
                n.y = static_cast<float>(bits.sget(7)) / 64.0f;
                const float zz = 1.0f - n.x * n.x - n.y * n.y;
                n.z = (zz > 0 ? std::sqrt(zz) : 0.0f) * (bits.get(1) ? -1.0f : 1.0f);
            }
            m->normals.push_back(n);
        }
        const std::size_t normalsEnd = bits.align();
        Reader pr{d, normalsEnd};
        const int attrBits = pr.u8(), vertBits = pr.u8(), uvBits = pr.u8();
        pr.u8();
        Bits pb{d, pr.p};
        for (int shape = 3; shape <= 4; ++shape) {
            const int count = shape == 3 ? nT3 : nT4;
            const auto& owner = shape == 3 ? tri : quad;
            for (int i = 0; i < count; ++i) {
                Poly p;
                p.n = shape;
                p.attr = attrBits ? static_cast<int>(pb.get(attrBits)) : 0;
                for (int k = 0; k < shape; ++k) {
                    p.v[k] = static_cast<int>(pb.get(vertBits));
                    if (p.v[k] >= nV) bad("MBAC vertex index");
                }
                for (int k = 0; k < shape * 2; ++k) p.uv[k] = static_cast<int>(pb.get(uvBits));
                if (static_cast<std::size_t>(i) < owner.size()) {
                    p.pattern = owner[static_cast<std::size_t>(i)].first;
                    p.tex = owner[static_cast<std::size_t>(i)].second;
                }
                m->polys.push_back(p);
            }
        }
        Reader br{d, pb.align()};
        int v = 0;
        for (int i = 0; i < nB; ++i) {
            Bone bone;
            bone.count = br.u16();
            bone.parent = br.s16();
            for (float& e : bone.m) e = static_cast<float>(br.s16());
            for (int k : {0, 1, 2, 4, 5, 6, 8, 9, 10}) bone.m[k] /= 4096.0f;
            for (int k = 0; k < bone.count && v < nV; ++k) m->boneOf.push_back(i);
            v += bone.count;
            m->bones.push_back(bone);
        }
        m->boneOf.resize(static_cast<std::size_t>(nV), 0);
    } catch (JavaThrow& e) {
        hostLog("micro3d: an .mbac file did not parse (" + jutf8(e.ex->toString()) + "); it is not drawn");
        return std::make_shared<Model>();
    }
    return m;
}

// .mtra version 5: see the oracle's ActionTable.walk (the same walk; frames feed getNumFrame).
std::shared_ptr<Motion> parseMotion(const std::vector<std::uint8_t>& d, std::vector<jint>& frames) {
    if (d.size() < 28 || d[0] != 'M' || d[1] != 'T' || d[2] != 5) bad("not an MTRA version 5 file");
    auto motion = std::make_shared<Motion>();
    Reader r{d, 4};
    const int actions = r.u16(), segments = r.u16();
    r.p = 28;
    auto keys = [&](std::vector<Key>& out, bool roll) {
        const int n = r.u16();
        r.need(static_cast<std::size_t>(n) * (roll ? 4 : 8));
        for (int i = 0; i < n; ++i) {
            Key k;
            k.frame = r.u16();
            k.x = static_cast<float>(r.s16());
            k.y = roll ? 0 : static_cast<float>(r.s16());
            k.z = roll ? 0 : static_cast<float>(r.s16());
            out.push_back(k);
        }
    };
    for (int a = 0; a < actions; ++a) {
        ActionData act;
        act.keyframes = r.u16();
        frames.push_back(act.keyframes);
        for (int s = 0; s < segments; ++s) {
            SegmentAnim sa;
            sa.type = r.u8();
            switch (sa.type) {
                case 0:
                    for (float& e : sa.m) e = static_cast<float>(r.s16());
                    for (int k : {0, 1, 2, 4, 5, 6, 8, 9, 10}) sa.m[k] /= 4096.0f;
                    break;
                case 1: break;
                case 2: keys(sa.t, false); keys(sa.s, false); keys(sa.r, false); keys(sa.roll, true); break;
                case 3:
                    sa.constT.x = static_cast<float>(r.s16());
                    sa.constT.y = static_cast<float>(r.s16());
                    sa.constT.z = static_cast<float>(r.s16());
                    keys(sa.r, false);
                    sa.constRoll = static_cast<float>(r.s16());
                    break;
                case 4: keys(sa.r, false); keys(sa.roll, true); break;
                case 5: keys(sa.r, false); break;
                case 6: keys(sa.t, false); keys(sa.r, false); keys(sa.roll, true); break;
                default: bad("unknown MTRA segment type");
            }
            act.segments.push_back(std::move(sa));
        }
        const int n = r.u16();
        r.need(static_cast<std::size_t>(n) * 6);
        for (int i = 0; i < n; ++i) {
            const int f = r.u16();
            act.patterns.push_back({f, r.u32()});
        }
        motion->actions.push_back(std::move(act));
    }
    return motion;
}

// 8-bit palettized BMP (bottom-up rows, 4-byte aligned).
void decodeTexture(Texture& t, const std::vector<std::uint8_t>& d) {
    static std::uint64_t serials = 0;
    t.serial = ++serials;
    if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') bad("not a BMP texture");
    Reader r{d, 10};
    const std::uint32_t offset = r.u32();
    const std::uint32_t header = r.u32();
    const int w = static_cast<int>(r.u32());
    const int hRaw = static_cast<int>(r.u32());
    r.u16();
    const int bpp = r.u16();
    if (bpp != 8) bad("only 8-bit BMP textures");
    std::uint32_t colors = 0;
    if (header >= 40) {
        Reader c{d, 46};
        colors = c.u32();
    }
    if (colors == 0 || colors > 256) colors = 256;
    const int h = hRaw < 0 ? -hRaw : hRaw;
    const std::size_t pal = 14 + header;
    for (std::uint32_t i = 0; i < colors && pal + i * 4 + 3 < d.size(); ++i)
        t.palette[i] = 0xff000000u | (static_cast<std::uint32_t>(d[pal + i * 4 + 2]) << 16) |
                       (static_cast<std::uint32_t>(d[pal + i * 4 + 1]) << 8) | d[pal + i * 4];
    const std::size_t stride = (static_cast<std::size_t>(w) + 3) & ~std::size_t(3);
    if (w <= 0 || h <= 0 || offset + stride * static_cast<std::size_t>(h) > d.size()) bad("truncated BMP texture");
    t.width = w;
    t.height = h;
    t.index.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        const int src = hRaw > 0 ? h - 1 - y : y;
        std::memcpy(&t.index[static_cast<std::size_t>(y) * static_cast<std::size_t>(w)], &d[offset + static_cast<std::size_t>(src) * stride],
                    static_cast<std::size_t>(w));
    }
}

// ---------------------------------------------------------------- drawing

namespace {
struct ScreenVertex {
    float x, y, z, u, v, light;
};
struct Triangle {
    ScreenVertex p[3];
    const Texture* tex;
    std::uint32_t color;     // untextured fill (0xRRGGBB)
    int blend;               // 0 none, 1 half, 2 add, 3 sub
    bool colorKey;
    float depth;
};
} // namespace

struct Graphics3D::Pending {
    std::vector<Triangle> tris;
    std::vector<Ref<Texture>> keep;  // textures referenced until flush
};

namespace {
// The bone's matrix for the figure's posture: the animation's segment at the frame (16.16).
void segmentMatrix(const SegmentAnim& s, float frame, float* out) {
    auto sample = [&](const std::vector<Key>& k, V3 def) -> V3 {
        if (k.empty()) return def;
        if (frame <= static_cast<float>(k.front().frame)) return {k.front().x, k.front().y, k.front().z};
        for (std::size_t i = 1; i < k.size(); ++i) {
            if (frame <= static_cast<float>(k[i].frame)) {
                const float span = static_cast<float>(k[i].frame - k[i - 1].frame);
                const float t = span > 0 ? (frame - static_cast<float>(k[i - 1].frame)) / span : 1.0f;
                return {k[i - 1].x + (k[i].x - k[i - 1].x) * t, k[i - 1].y + (k[i].y - k[i - 1].y) * t, k[i - 1].z + (k[i].z - k[i - 1].z) * t};
            }
        }
        return {k.back().x, k.back().y, k.back().z};
    };
    if (s.type == 0) {
        std::memcpy(out, s.m, sizeof s.m);
        return;
    }
    const float ident[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (s.type == 1) {
        std::memcpy(out, ident, sizeof ident);
        return;
    }
    const V3 t = s.type == 3 ? s.constT : sample(s.t, {0, 0, 0});
    const V3 sc = sample(s.s, {4096, 4096, 4096});
    V3 dir = sample(s.r, {0, 0, 4096});
    const float roll = (s.type == 3 ? s.constRoll : sample(s.roll, {0, 0, 0}).x) * 6.28318530718f / 4096.0f;
    // rotation taking +Z to the direction vector, after a roll about Z
    float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len <= 0) len = 1, dir = {0, 0, 1};
    const float dx = dir.x / len, dy = dir.y / len, dz = dir.z / len;
    float rot[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    const float c = dz, sAxis = std::sqrt(dx * dx + dy * dy);
    if (sAxis > 1e-6f) {
        const float ax = -dy / sAxis, ay = dx / sAxis;  // axis = Z x dir, normalized
        const float oc = 1 - c;
        rot[0] = c + ax * ax * oc; rot[1] = ax * ay * oc; rot[2] = ay * sAxis;
        rot[4] = ay * ax * oc; rot[5] = c + ay * ay * oc; rot[6] = -ax * sAxis;
        rot[8] = -ay * sAxis; rot[9] = ax * sAxis; rot[10] = c;
    } else if (c < 0) {
        rot[0] = 1; rot[5] = -1; rot[10] = -1;
    }
    const float cr = std::cos(roll), sr = std::sin(roll);
    const float rz[12] = {cr, -sr, 0, 0, sr, cr, 0, 0, 0, 0, 1, 0};
    const float scale[12] = {sc.x / 4096.0f, 0, 0, 0, 0, sc.y / 4096.0f, 0, 0, 0, 0, sc.z / 4096.0f, 0};
    float r1[12];
    mul(rot, rz, r1);
    mul(r1, scale, out);
    out[3] = t.x;
    out[7] = t.y;
    out[11] = t.z;
}

// The width the projection is scaled to: the phone's screen width when drawing into the screen (the
// port's screen image is as tall as the canvas but widened to the window), otherwise the image's own.
// The game centres its 3D view in the original layout, so the widened screen must not zoom it.
int targetWidth(Graphics3D& g) {
    if (g.target == nullptr || g.target->target == nullptr) return hostCanvasWidth();
    const Ref<Image>& image = g.target->target;
    if (image->getHeight() == hostCanvasHeight() && image->getWidth() > hostCanvasWidth()) return hostCanvasWidth();
    return image->getWidth();
}

// Projects a view-space point; false behind the near plane.
bool project(const FigureLayout& L, Graphics3D& g, const V3& p, jint x, jint y, ScreenVertex& out) {
    const float cx = static_cast<float>(L.centerX + x), cy = static_cast<float>(L.centerY + y);
    out.z = p.z;
    switch (L.projection) {
        case 2:
        case 3: {
            const float nearZ = static_cast<float>(std::max(1, L.nearZ));
            if (p.z < nearZ) return false;
            float f;
            if (L.projection == 2) {
                const float half = static_cast<float>(std::clamp(L.angle, 1, 2047)) * 3.14159265f / 4096.0f;
                f = static_cast<float>(targetWidth(g)) * 0.5f / std::tan(half);
            } else {
                f = static_cast<float>(targetWidth(g)) * nearZ / static_cast<float>(std::max(1, L.width));
            }
            out.x = cx + p.x * f / p.z;
            out.y = cy + p.y * f / p.z;
            return true;
        }
        case 1:
            out.x = cx + p.x * static_cast<float>(targetWidth(g)) / static_cast<float>(std::max(1, L.width));
            out.y = cy + p.y * static_cast<float>(targetWidth(g)) / static_cast<float>(std::max(1, L.width));
            return true;
        default:
            out.x = cx + p.x * static_cast<float>(L.scaleX) / 4096.0f;
            out.y = cy + p.y * static_cast<float>(L.scaleY) / 4096.0f;
            return true;
    }
}

void layoutMatrix(FigureLayout& L, float* out) {
    Ref<AffineTrans> a = L.getAffineTrans();
    if (a == nullptr) {
        const float ident[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        std::memcpy(out, ident, sizeof ident);
        return;
    }
    const jint v[12] = {a->m00, a->m01, a->m02, a->m03, a->m10, a->m11, a->m12, a->m13, a->m20, a->m21, a->m22, a->m23};
    for (int i = 0; i < 12; ++i) out[i] = static_cast<float>(v[i]) / ((i % 4 == 3) ? 1.0f : 4096.0f);
}

void addTriangle(Graphics3D& g, const ScreenVertex& a, const ScreenVertex& b, const ScreenVertex& c, const Texture* tex,
                 std::uint32_t color, int blend, bool colorKey, bool twoSided) {
    const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!twoSided && area <= 0) return;  // back face (front faces wind clockwise on screen, y down)
    Triangle t{{a, b, c}, tex, color, blend, colorKey, (a.z + b.z + c.z) / 3.0f};
    g.pending->tris.push_back(t);
}

std::uint32_t shade(std::uint32_t c, float light) {
    if (light >= 0.999f) return c;
    const float l = std::max(0.0f, light);
    const auto ch = [&](int s) { return static_cast<std::uint32_t>(std::min(255.0f, static_cast<float>((c >> s) & 255) * l)) << s; };
    return ch(16) | ch(8) | ch(0);
}

void plot(std::uint32_t& dst, std::uint32_t src, int blend) {
    const auto ch = [](std::uint32_t v, int s) { return static_cast<int>((v >> s) & 255); };
    std::uint32_t out = 0;
    for (int s : {16, 8, 0}) {
        const int d = ch(dst, s), c = ch(src, s);
        const int v = blend == 1 ? (d + c) >> 1 : blend == 2 ? std::min(255, d + c) : blend == 3 ? std::max(0, d - c) : c;
        out |= static_cast<std::uint32_t>(v) << s;
    }
    dst = 0xff000000u | out;
}

// One triangle into the bound Graphics (its translation and clip), depth-tested against the flush's
// depth buffer (1/z, larger = nearer); opaque triangles write depth, blended ones do not. Texture
// coordinates and lighting are perspective-correct (interpolated over 1/z).
void raster(Graphics& g, std::vector<float>& depth, const Triangle& t) {
    Image* img = g.target.get();
    if (img == nullptr) return;
    const int x0 = std::max(g.clipX, 0), y0 = std::max(g.clipY, 0);
    const int x1 = std::min(g.clipX + g.clipW, img->width), y1 = std::min(g.clipY + g.clipH, img->height);
    ScreenVertex v[3] = {t.p[0], t.p[1], t.p[2]};
    float iz[3];
    for (int k = 0; k < 3; ++k) {
        v[k].x += static_cast<float>(g.tx);
        v[k].y += static_cast<float>(g.ty);
        iz[k] = 1.0f / std::max(1.0f, v[k].z);
    }
    const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
    if (std::fabs(area) < 1e-6f) return;
    const int minX = std::max(x0, static_cast<int>(std::floor(std::min({v[0].x, v[1].x, v[2].x}))));
    const int maxX = std::min(x1 - 1, static_cast<int>(std::ceil(std::max({v[0].x, v[1].x, v[2].x}))));
    const int minY = std::max(y0, static_cast<int>(std::floor(std::min({v[0].y, v[1].y, v[2].y}))));
    const int maxY = std::min(y1 - 1, static_cast<int>(std::ceil(std::max({v[0].y, v[1].y, v[2].y}))));
    if (minX > maxX || minY > maxY) return;
    std::uint32_t* px = img->pixels.data();
    const std::size_t stride = static_cast<std::size_t>(img->width);
    const float inv = 1.0f / area;
    const bool textured = t.tex != nullptr && t.tex->width > 0;
    for (int y = minY; y <= maxY; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            const float pxf = static_cast<float>(x) + 0.5f;
            const float w0 = ((v[1].x - pxf) * (v[2].y - py) - (v[1].y - py) * (v[2].x - pxf)) * inv;
            const float w1 = ((v[2].x - pxf) * (v[0].y - py) - (v[2].y - py) * (v[0].x - pxf)) * inv;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            const std::size_t at = static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x);
            const float z = w0 * iz[0] + w1 * iz[1] + w2 * iz[2];
            if (z < depth[at]) continue;
            const float a0 = w0 * iz[0] / z, a1 = w1 * iz[1] / z, a2 = w2 * iz[2] / z;
            std::uint32_t color = t.color;
            if (textured) {
                const int u = static_cast<int>(a0 * v[0].u + a1 * v[1].u + a2 * v[2].u);
                const int vv = static_cast<int>(a0 * v[0].v + a1 * v[1].v + a2 * v[2].v);
                const std::uint8_t idx = t.tex->index[static_cast<std::size_t>(std::clamp(vv, 0, t.tex->height - 1)) * static_cast<std::size_t>(t.tex->width) +
                                                      static_cast<std::size_t>(std::clamp(u, 0, t.tex->width - 1))];
                if (t.colorKey && idx == 0) continue;
                color = t.tex->palette[idx] & 0xffffffu;
            }
            if (t.blend == 0) depth[at] = z;
            plot(px[at], shade(color, a0 * v[0].light + a1 * v[1].light + a2 * v[2].light), t.blend);
        }
    }
}
} // namespace

void beginFrame(Graphics3D& g) { g.pending = std::make_shared<Graphics3D::Pending>(); }

void queueFigure(Graphics3D& g, Figure& figure, jint x, jint y, FigureLayout& layout, Effect3D& effect) {
    if (!g.pending) beginFrame(g);
    const Model* m = figure.model.get();
    if (m == nullptr || m->polys.empty()) return;
    // bone matrices: the posture's animation, else the model's own
    std::vector<std::array<float, 12>> world(m->bones.size());
    const ActionData* act = nullptr;
    if (figure.act != nullptr && figure.act->motion && figure.action < static_cast<jint>(figure.act->motion->actions.size()))
        act = &figure.act->motion->actions[static_cast<std::size_t>(figure.action)];
    const float frame = static_cast<float>(figure.frame) / 65536.0f;
    for (std::size_t i = 0; i < m->bones.size(); ++i) {
        float local[12];
        std::memcpy(local, m->bones[i].m, sizeof local);
        if (act && i < act->segments.size()) {
            float anim[12];
            segmentMatrix(act->segments[i], frame, anim);
            mul(m->bones[i].m, anim, local);  // the animation moves the bone about its own joint
        }
        const int parent = m->bones[i].parent;
        if (parent >= 0 && static_cast<std::size_t>(parent) < i) mul(world[static_cast<std::size_t>(parent)].data(), local, world[i].data());
        else std::memcpy(world[i].data(), local, sizeof local);
    }
    std::uint32_t patternBits = static_cast<std::uint32_t>(figure.pattern);
    if (act)
        for (const auto& p : act->patterns)
            if (static_cast<float>(p.first) <= frame) patternBits = p.second;
    float view[12];
    layoutMatrix(layout, view);
    // lighting: the light's direction in view space; intensity = ambient + directional * max(0, n . -L)
    const Light* light = effect.light.get();
    float lx = 0, ly = 0, lz = 1, amb = 1, dirI = 0;
    if (light != nullptr) {
        const Vector3D* d = light->direction.get();
        const float len = std::sqrt(static_cast<float>(d->x) * d->x + static_cast<float>(d->y) * d->y + static_cast<float>(d->z) * d->z);
        if (len > 0) lx = d->x / len, ly = d->y / len, lz = d->z / len;
        amb = static_cast<float>(light->ambIntensity) / 4096.0f;
        dirI = static_cast<float>(light->dirIntensity) / 4096.0f;
    }
    std::vector<ScreenVertex> sv(m->verts.size());
    std::vector<char> ok(m->verts.size());
    std::vector<float> lit(m->verts.size(), 1.0f);
    for (std::size_t i = 0; i < m->verts.size(); ++i) {
        float full[12];
        mul(view, world[static_cast<std::size_t>(m->boneOf[i])].data(), full);
        ok[i] = project(layout, g, apply(full, m->verts[i]), x, y, sv[i]);
        if (light != nullptr) {
            V3 n = rotate(full, m->normals[i]);
            const float nl = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
            if (nl > 0) n.x /= nl, n.y /= nl, n.z /= nl;
            lit[i] = amb + dirI * std::max(0.0f, -(n.x * lx + n.y * ly + n.z * lz));
        }
    }
    Ref<Texture> tex0 = figure.getTexture();
    for (const Poly& p : m->polys) {
        if (p.pattern != 0 && !(patternBits & (1u << p.pattern))) continue;
        bool visible = true;
        for (int k = 0; k < p.n; ++k) visible = visible && ok[static_cast<std::size_t>(p.v[k])];
        if (!visible) continue;
        Ref<Texture> tex = tex0;
        if (figure.textures != nullptr && p.tex < figure.textures.length()) tex = figure.textures[p.tex];
        if (tex != nullptr) g.pending->keep.push_back(tex);
        const bool lighting = (p.attr & 32) != 0;
        const int blend = effect.transparency ? (p.attr >> 1) & 3 : 0;
        ScreenVertex c[4];
        for (int k = 0; k < p.n; ++k) {
            c[k] = sv[static_cast<std::size_t>(p.v[k])];
            c[k].u = static_cast<float>(p.uv[k * 2]) + 0.5f;
            c[k].v = static_cast<float>(p.uv[k * 2 + 1]) + 0.5f;
            c[k].light = lighting ? lit[static_cast<std::size_t>(p.v[k])] : 1.0f;
        }
        const bool twoSided = (p.attr & 16) != 0;
        addTriangle(g, c[0], c[1], c[2], tex.get(), 0x808080, blend, (p.attr & 1) != 0, twoSided);
        // .mbac quads list their corners in strip order (renderPrimitives' quads in loop order)
        if (p.n == 4) addTriangle(g, c[2], c[1], c[3], tex.get(), 0x808080, blend, (p.attr & 1) != 0, twoSided);
    }
}

// renderPrimitives: triangles (3 vertices) and quads (4) with texture coordinates or a colour per
// command or face; points, lines and point sprites are not drawn yet.
void queuePrimitives(Graphics3D& g, const Ref<Texture>& texture, jint x, jint y, FigureLayout& layout, Effect3D& effect,
                     jint command, jint numPrimitives, const Arr<jint>& vertexCoords, const Arr<jint>&,
                     const Arr<jint>& textureCoords, const Arr<jint>& colors) {
    if (!g.pending) beginFrame(g);
    const int prim = (command >> 24) & 7;
    if (prim != 3 && prim != 4) return;
    const int n = prim;
    const bool textured = ((command >> 12) & 3) != 0 && texture != nullptr;
    const int colorMode = (command >> 10) & 3;  // 1 per command, 2 per face
    const int blend = effect.transparency ? (command >> 5) & 3 : 0;
    const bool colorKey = (command & 16) != 0;
    if (texture != nullptr) g.pending->keep.push_back(texture);
    float view[12];
    layoutMatrix(layout, view);
    const jint count = vertexCoords.length() / 3;
    for (jint i = 0; i < numPrimitives; ++i) {
        ScreenVertex c[4];
        bool ok = true;
        for (int k = 0; k < n; ++k) {
            const jint vi = i * n + k;
            if (vi >= count) return;
            V3 p{static_cast<float>(vertexCoords[vi * 3]), static_cast<float>(vertexCoords[vi * 3 + 1]), static_cast<float>(vertexCoords[vi * 3 + 2])};
            ok = ok && project(layout, g, apply(view, p), x, y, c[k]);
            c[k].u = c[k].v = 0;
            if (textured && textureCoords != nullptr && vi * 2 + 1 < textureCoords.length()) {
                c[k].u = static_cast<float>(textureCoords[vi * 2]) + 0.5f;
                c[k].v = static_cast<float>(textureCoords[vi * 2 + 1]) + 0.5f;
            }
            c[k].light = 1.0f;
        }
        if (!ok) continue;
        std::uint32_t color = 0xffffff;
        if (colors != nullptr && colors.length() > 0) {
            const jint ci = colorMode == 2 ? std::min(i, colors.length() - 1) : 0;
            color = static_cast<std::uint32_t>(colors[ci]) & 0xffffffu;
        }
        const Texture* tex = textured ? texture.get() : nullptr;
        addTriangle(g, c[0], c[1], c[2], tex, color, blend, colorKey, true);
        if (n == 4) addTriangle(g, c[0], c[2], c[3], tex, color, blend, colorKey, true);  // corners in loop order
    }
}

// flush: the queued triangles into the bound Graphics, with a depth buffer for this flush.
void drawPending(Graphics3D& g) {
    if (!g.pending || g.target == nullptr) return;
    auto& tris = g.pending->tris;
    Graphics& target = *g.target.get();
    if (target.target == nullptr) return;
    // opaque first (depth-tested and written), then the blended ones far to near (tested only)
    std::stable_sort(tris.begin(), tris.end(), [](const Triangle& a, const Triangle& b) {
        if ((a.blend != 0) != (b.blend != 0)) return a.blend == 0;
        return a.blend != 0 && a.depth > b.depth;
    });
    // HD 3D (hd3d.h): the same triangles, in the same order, for a host that draws them at its resolution
    const bool hd = !tris.empty() && hd3d::capturing(&target);
    if (hd) {
        hd3d::Flush& f = hd3d::beginFlush(*target.target, target.clipX, target.clipY, target.clipW, target.clipH);
        f.vertices.reserve(tris.size() * 3);
        const float tx = static_cast<float>(target.tx), ty = static_cast<float>(target.ty);
        for (const Triangle& t : tris) {
            int texture = -1;
            if (t.tex != nullptr && t.tex->width > 0) {
                hd3d::TextureView view;
                view.serial = t.tex->serial;
                view.width = t.tex->width;
                view.height = t.tex->height;
                view.index = t.tex->index.data();
                view.palette = t.tex->palette;
                texture = hd3d::addTexture(const_cast<Texture*>(t.tex), view);
            }
            const bool colorKey = texture >= 0 && t.colorKey;
            if (f.batches.empty() || f.batches.back().texture != texture || f.batches.back().blend != t.blend || f.batches.back().colorKey != colorKey) {
                hd3d::Batch b;
                b.first = static_cast<std::uint32_t>(f.vertices.size());
                b.texture = texture;
                b.blend = t.blend;
                b.colorKey = colorKey;
                f.batches.push_back(b);
            }
            for (const ScreenVertex& v : t.p)
                f.vertices.push_back({v.x + tx, v.y + ty, std::max(1.0f, v.z), v.u, v.v, v.light, t.color});
            f.batches.back().count += 3;
        }
    }
    std::vector<float> depth(static_cast<std::size_t>(target.target->width) * static_cast<std::size_t>(target.target->height), 0.0f);
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const Triangle& t : tris) {
        raster(target, depth, t);
        for (const ScreenVertex& v : t.p) {
            minX = std::min(minX, v.x); maxX = std::max(maxX, v.x);
            minY = std::min(minY, v.y); maxY = std::max(maxY, v.y);
        }
    }
    if (!tris.empty()) {
        // the region this flush may have drawn, inside the clip (for the interpolation recording)
        const jint x0 = std::max(target.clipX, static_cast<jint>(std::floor(minX)) + target.tx);
        const jint y0 = std::max(target.clipY, static_cast<jint>(std::floor(minY)) + target.ty);
        const jint x1 = std::min(target.clipX + target.clipW, static_cast<jint>(std::ceil(maxX)) + target.tx + 1);
        const jint y1 = std::min(target.clipY + target.clipH, static_cast<jint>(std::ceil(maxY)) + target.ty + 1);
        recordPixels(target, x0, y0, x1 - x0, y1 - y0);
    }
    if (hd) hd3d::endFlush(*target.target);
    tris.clear();
    g.pending->keep.clear();
}

} // namespace micro3d
} // namespace j2me
