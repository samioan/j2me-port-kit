// M3G object model, argument checks and loader: see m3g.h. Each member mirrors the oracle's Java
// adapter (oracle/adapter/javax/microedition/m3g) so a game reads back the same values on both sides.
#include "m3g.h"

#include "inflate.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace j2me {
namespace m3g {
namespace {
[[noreturn]] void illegalArgument() { throwJava("java.lang.IllegalArgumentException", ""); }
[[noreturn]] void outOfBounds() { throwJava("java.lang.IndexOutOfBoundsException", ""); }
[[noreturn]] void illegalState(const char* m) { throwJava("java.lang.IllegalStateException", m); }

// float 4x4 helpers (the adapter's M)
void mul16(const float* a, const float* b, float* out) {
    float r[16];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
    std::memcpy(out, r, sizeof r);
}
void quat16(float x, float y, float z, float w, float* m) {
    const float n = std::sqrt(x * x + y * y + z * z + w * w);
    x /= n; y /= n; z /= n; w /= n;
    const float r[16] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0,
                         2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0,
                         2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0, 0, 0, 0, 1};
    std::memcpy(m, r, sizeof r);
}
void rotation16(float angle, float ax, float ay, float az, float* m) {
    const float len = std::sqrt(ax * ax + ay * ay + az * az);
    if (angle == 0 || len == 0) {
        const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::memcpy(m, id, sizeof id);
        return;
    }
    const double a = angle * 3.14159265358979323846 / 180.0;
    const float h = static_cast<float>(std::sin(a / 2)) / len;
    quat16(ax * h, ay * h, az * h, static_cast<float>(std::cos(a / 2)), m);
}
bool invert16(const float* m, float* out) {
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
void checkArray(const Arr<jfloat>& a, jint min) {
    if (a == nullptr) throwNullPointer();
    if (a.length() < min) illegalArgument();
}
} // namespace

// ---------------------------------------------------------------- Object3D

void Object3D::references(std::vector<Object3D*>& out) {
    for (auto& t : tracks) out.push_back(t.get());
}
Ref<Object3D> Object3D::find(jint id) {
    if (userID == id) return Ref<Object3D>(this);
    std::vector<Object3D*> refs;
    references(refs);
    for (Object3D* o : refs) {
        Ref<Object3D> f = o->find(id);
        if (f != nullptr) return f;
    }
    return nullptr;
}
jint Object3D::getReferences(const Arr<Ref<Object3D>>& out) {
    std::vector<Object3D*> refs;
    references(refs);
    if (out != nullptr) {
        if (out.length() < static_cast<jint>(refs.size())) illegalArgument();
        for (std::size_t i = 0; i < refs.size(); ++i) out[static_cast<jint>(i)] = Ref<Object3D>(refs[i]);
    }
    return static_cast<jint>(refs.size());
}
void Object3D::addAnimationTrack(const Ref<AnimationTrack>& t) {
    if (t == nullptr) throwNullPointer();
    for (auto& x : tracks) if (x == t) illegalArgument();
    tracks.push_back(t);
}
Ref<AnimationTrack> Object3D::getAnimationTrack(jint index) {
    if (index < 0 || index >= static_cast<jint>(tracks.size())) outOfBounds();
    return tracks[static_cast<std::size_t>(index)];
}
void Object3D::removeAnimationTrack(const Ref<AnimationTrack>& t) {
    for (auto it = tracks.begin(); it != tracks.end(); ++it)
        if (*it == t) { tracks.erase(it); return; }
}

// ---------------------------------------------------------------- Transform

void Transform::setIdentity() { for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1.0f : 0.0f; }
void Transform::set(const Ref<Transform>& t) {
    if (t == nullptr) throwNullPointer();
    std::memcpy(m, t->m, sizeof m);
}
void Transform::set(const Arr<jfloat>& a) {
    checkArray(a, 16);
    std::memcpy(m, a.raw(), sizeof m);
}
void Transform::get(const Arr<jfloat>& a) {
    checkArray(a, 16);
    std::memcpy(a.raw(), m, sizeof m);
}
void Transform::invert() {
    float inv[16];
    if (!invert16(m, inv)) throwJava("java.lang.ArithmeticException", "singular matrix");
    std::memcpy(m, inv, sizeof m);
}
void Transform::transpose() {
    for (int r = 0; r < 4; ++r)
        for (int c = r + 1; c < 4; ++c) std::swap(m[r * 4 + c], m[c * 4 + r]);
}
void Transform::postMultiply(const Ref<Transform>& t) {
    if (t == nullptr) throwNullPointer();
    mul16(m, t->m, m);
}
void Transform::postScale(jfloat sx, jfloat sy, jfloat sz) {
    const float s[16] = {sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0, 0, 0, 1};
    mul16(m, s, m);
}
void Transform::postTranslate(jfloat tx, jfloat ty, jfloat tz) {
    const float t[16] = {1, 0, 0, tx, 0, 1, 0, ty, 0, 0, 1, tz, 0, 0, 0, 1};
    mul16(m, t, m);
}
void Transform::postRotate(jfloat angle, jfloat ax, jfloat ay, jfloat az) {
    if (angle != 0 && ax == 0 && ay == 0 && az == 0) illegalArgument();
    float r[16];
    rotation16(angle, ax, ay, az, r);
    mul16(m, r, m);
}
void Transform::postRotateQuat(jfloat qx, jfloat qy, jfloat qz, jfloat qw) {
    if (qx == 0 && qy == 0 && qz == 0 && qw == 0) illegalArgument();
    float r[16];
    quat16(qx, qy, qz, qw, r);
    mul16(m, r, m);
}
void Transform::transform(const Arr<jfloat>& v) {
    if (v == nullptr) throwNullPointer();
    if (v.length() % 4 != 0) illegalArgument();
    for (jint i = 0; i < v.length(); i += 4) {
        const float x = v[i], y = v[i + 1], z = v[i + 2], q = v[i + 3];
        for (int r = 0; r < 4; ++r) v[i + r] = m[r * 4] * x + m[r * 4 + 1] * y + m[r * 4 + 2] * z + m[r * 4 + 3] * q;
    }
}

// ---------------------------------------------------------------- Transformable, Node, Group, World

void Transformable::setOrientation(jfloat a, jfloat x, jfloat y, jfloat z) {
    if (a != 0 && x == 0 && y == 0 && z == 0) illegalArgument();
    angle = a; ax = x; ay = y; az = z;
}
void Transformable::getOrientation(const Arr<jfloat>& out) {
    checkArray(out, 4);
    out[0] = angle; out[1] = ax; out[2] = ay; out[3] = az;
}
void Transformable::getScale(const Arr<jfloat>& out) {
    checkArray(out, 3);
    out[0] = sx; out[1] = sy; out[2] = sz;
}
void Transformable::getTranslation(const Arr<jfloat>& out) {
    checkArray(out, 3);
    out[0] = tx; out[1] = ty; out[2] = tz;
}
void Transformable::setTransform(const Ref<Transform>& t) {
    if (t == nullptr) matrix->setIdentity();
    else matrix->set(t);
}
void Transformable::getTransform(const Ref<Transform>& t) {
    if (t == nullptr) throwNullPointer();
    t->set(matrix);
}
void Transformable::composite(float* out) const {
    float r[16] = {1, 0, 0, tx, 0, 1, 0, ty, 0, 0, 1, tz, 0, 0, 0, 1}, rot[16];
    rotation16(angle, ax, ay, az, rot);
    mul16(r, rot, r);
    const float s[16] = {sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0, 0, 0, 1};
    mul16(r, s, r);
    mul16(r, matrix->m, out);
}
void Transformable::getCompositeTransform(const Ref<Transform>& t) {
    if (t == nullptr) throwNullPointer();
    composite(t->m);
}

jboolean Node::getTransformTo(const Ref<Node>& target, const Ref<Transform>& t) {
    if (target == nullptr || t == nullptr) throwNullPointer();
    return false;
}
void Node::setAlphaFactor(jfloat a) {
    if (a < 0 || a > 1) illegalArgument();
    alpha = a;
}

void Group::references(std::vector<Object3D*>& out) {
    Object3D::references(out);
    for (auto& c : children) out.push_back(c.get());
}
void Group::addChild(const Ref<Node>& child) {
    if (child == nullptr) throwNullPointer();
    if (child.get() == this || dynamic_cast<World*>(child.get()) != nullptr || child->parent != nullptr) illegalArgument();
    for (Node* n = this; n != nullptr; n = n->parent) if (n == child.get()) illegalArgument();
    child->parent = this;
    children.push_back(child);
}
void Group::removeChild(const Ref<Node>& child) {
    if (child == nullptr) return;
    for (auto it = children.begin(); it != children.end(); ++it)
        if (*it == child) {
            children.erase(it);
            child->parent = nullptr;
            return;
        }
}
Ref<Node> Group::getChild(jint index) {
    if (index < 0 || index >= static_cast<jint>(children.size())) outOfBounds();
    return children[static_cast<std::size_t>(index)];
}

void World::references(std::vector<Object3D*>& out) {
    Group::references(out);
    if (camera != nullptr) out.push_back(camera.get());
    if (background != nullptr) out.push_back(background.get());
}
void World::setActiveCamera(const Ref<Camera>& c) {
    if (c == nullptr) throwNullPointer();
    camera = c;
}

// ---------------------------------------------------------------- Camera, Light

void Camera::setParallel(jfloat h, jfloat a, jfloat n, jfloat f) {
    if (h <= 0 || a <= 0) illegalArgument();
    projection = PARALLEL; fovy = h; aspect = a; nearZ = n; farZ = f;
}
void Camera::setPerspective(jfloat fy, jfloat a, jfloat n, jfloat f) {
    if (fy <= 0 || fy >= 180 || a <= 0 || n <= 0 || f <= 0) illegalArgument();
    projection = PERSPECTIVE; fovy = fy; aspect = a; nearZ = n; farZ = f;
}
void Camera::setGeneric(const Ref<Transform>& t) {
    if (t == nullptr) throwNullPointer();
    projection = GENERIC;
    generic->set(t);
}
jint Camera::getProjection(const Ref<Transform>& t) {
    if (t != nullptr) t->set(generic);
    return projection;
}
jint Camera::getProjection(const Arr<jfloat>& p) {
    if (p != nullptr) {
        if (p.length() < 4) illegalArgument();
        p[0] = fovy; p[1] = aspect; p[2] = nearZ; p[3] = farZ;
    }
    return projection;
}

void Light::setMode(jint m) {
    if (m < AMBIENT || m > SPOT) illegalArgument();
    mode = m;
}
void Light::setSpotAngle(jfloat a) {
    if (a < 0 || a > 90) illegalArgument();
    spotAngle = a;
}
void Light::setSpotExponent(jfloat e) {
    if (e < 0 || e > 128) illegalArgument();
    spotExponent = e;
}
void Light::setAttenuation(jfloat c0, jfloat l0, jfloat q0) {
    if (c0 < 0 || l0 < 0 || q0 < 0 || (c0 == 0 && l0 == 0 && q0 == 0)) illegalArgument();
    c = c0; l = l0; q = q0;
}

// ---------------------------------------------------------------- Image2D, Texture2D

namespace {
void checkFormat(jint f) {
    if (f < Image2D::ALPHA || f > Image2D::RGBA) illegalArgument();
}
jint bytesPerPixel(jint f) { return f == Image2D::RGBA ? 4 : f == Image2D::RGB ? 3 : f == Image2D::LUMINANCE_ALPHA ? 2 : 1; }
// one pixel of format f from bytes, as 0xAARRGGBB
std::uint32_t pixelOf(jint f, const std::uint8_t* p) {
    switch (f) {
        case Image2D::ALPHA: return (static_cast<std::uint32_t>(p[0]) << 24) | 0xFFFFFFu;
        case Image2D::LUMINANCE: return 0xFF000000u | (p[0] * 0x010101u);
        case Image2D::LUMINANCE_ALPHA: return (static_cast<std::uint32_t>(p[1]) << 24) | (p[0] * 0x010101u);
        case Image2D::RGB: return 0xFF000000u | (static_cast<std::uint32_t>(p[0]) << 16) | (p[1] << 8) | p[2];
        default: return (static_cast<std::uint32_t>(p[3]) << 24) | (static_cast<std::uint32_t>(p[0]) << 16) | (p[1] << 8) | p[2];
    }
}
// an lcdui image pixel reduced to format f (the channels a texture of that format keeps)
std::uint32_t reduce(jint f, std::uint32_t argb) {
    const std::uint32_t r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255, lum = (r * 77 + g * 151 + b * 28) >> 8;
    switch (f) {
        case Image2D::ALPHA: return (argb & 0xFF000000u) | 0xFFFFFFu;
        case Image2D::LUMINANCE: return 0xFF000000u | lum * 0x010101u;
        case Image2D::LUMINANCE_ALPHA: return (argb & 0xFF000000u) | lum * 0x010101u;
        case Image2D::RGB: return argb | 0xFF000000u;
        default: return argb;
    }
}
} // namespace

Image2D::Image2D(jint f, const Ref<Object>& image) {
    checkFormat(f);
    if (image == nullptr) throwNullPointer();
    Image* i = dynamic_cast<Image*>(image.get());
    if (i == nullptr) illegalArgument();
    format = f; width = i->width; height = i->height;
    pixels.resize(i->pixels.size());
    for (std::size_t k = 0; k < pixels.size(); ++k) pixels[k] = reduce(f, i->hasAlpha ? i->pixels[k] : (i->pixels[k] | 0xFF000000u));
}
Image2D::Image2D(jint f, jint w, jint h) {
    checkFormat(f);
    if (w <= 0 || h <= 0) illegalArgument();
    format = f; width = w; height = h; mutableImage = true;
    pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0xFFFFFFFFu);
}
Image2D::Image2D(jint f, jint w, jint h, const Arr<jbyte>& data) {
    checkFormat(f);
    if (data == nullptr) throwNullPointer();
    if (w <= 0 || h <= 0 || data.length() < w * h * bytesPerPixel(f)) illegalArgument();
    format = f; width = w; height = h;
    const auto* p = reinterpret_cast<const std::uint8_t*>(data.raw());
    pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (std::size_t k = 0; k < pixels.size(); ++k) pixels[k] = pixelOf(f, p + k * static_cast<std::size_t>(bytesPerPixel(f)));
}
Image2D::Image2D(jint f, jint w, jint h, const Arr<jbyte>& data, const Arr<jbyte>& palette) {
    checkFormat(f);
    if (data == nullptr || palette == nullptr) throwNullPointer();
    if (w <= 0 || h <= 0 || data.length() < w * h) illegalArgument();
    format = f; width = w; height = h;
    const auto* p = reinterpret_cast<const std::uint8_t*>(data.raw());
    const auto* pal = reinterpret_cast<const std::uint8_t*>(palette.raw());
    const jint bpp = bytesPerPixel(f), entries = palette.length() / bpp;
    pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (std::size_t k = 0; k < pixels.size(); ++k) pixels[k] = p[k] < entries ? pixelOf(f, pal + p[k] * bpp) : 0;
}
void Image2D::set(jint x, jint y, jint w, jint h, const Arr<jbyte>& data) {
    if (data == nullptr) throwNullPointer();
    if (!mutableImage) illegalState("");
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > width || y + h > height) illegalArgument();
    const auto* p = reinterpret_cast<const std::uint8_t*>(data.raw());
    const jint bpp = bytesPerPixel(format);
    if (data.length() < w * h * bpp) return;
    for (jint r = 0; r < h; ++r)
        for (jint c = 0; c < w; ++c)
            pixels[static_cast<std::size_t>((y + r) * width + x + c)] = pixelOf(format, p + (r * w + c) * bpp);
}

void Texture2D::references(std::vector<Object3D*>& out) {
    Object3D::references(out);
    if (image != nullptr) out.push_back(image.get());
}
void Texture2D::setImage(const Ref<Image2D>& i) {
    if (i == nullptr) throwNullPointer();
    const auto pow2 = [](jint v) { return v > 0 && v <= MAX && (v & (v - 1)) == 0; };
    if (!pow2(i->width) || !pow2(i->height)) illegalArgument();
    image = i;
}
void Texture2D::setFiltering(jint level, jint img) {
    if ((level != FILTER_BASE_LEVEL && level != FILTER_LINEAR && level != FILTER_NEAREST) || (img != FILTER_LINEAR && img != FILTER_NEAREST))
        illegalArgument();
    levelFilter = level; imageFilter = img;
}
void Texture2D::setWrapping(jint s, jint t) {
    if ((s != WRAP_CLAMP && s != WRAP_REPEAT) || (t != WRAP_CLAMP && t != WRAP_REPEAT)) illegalArgument();
    wrapS = s; wrapT = t;
}
void Texture2D::setBlending(jint f) {
    if (f < FUNC_ADD || f > FUNC_REPLACE) illegalArgument();
    blending = f;
}

// ---------------------------------------------------------------- appearance components

void Material::setColor(jint target, jint argb) {
    if (target == 0 || (target & ~(AMBIENT | DIFFUSE | EMISSIVE | SPECULAR)) != 0) illegalArgument();
    if (target & AMBIENT) ambient = argb & 0xFFFFFF;
    if (target & DIFFUSE) diffuse = argb;
    if (target & EMISSIVE) emissive = argb & 0xFFFFFF;
    if (target & SPECULAR) specular = argb & 0xFFFFFF;
}
jint Material::getColor(jint target) {
    switch (target) {
        case AMBIENT: return ambient;
        case DIFFUSE: return diffuse;
        case EMISSIVE: return emissive;
        case SPECULAR: return specular;
        default: illegalArgument();
    }
}
void Material::setShininess(jfloat s) {
    if (s < 0 || s > 128) illegalArgument();
    shininess = s;
}
void CompositingMode::setBlending(jint m) {
    if (m < ALPHA || m > REPLACE) illegalArgument();
    blending = m;
}
void CompositingMode::setAlphaThreshold(jfloat t) {
    if (t < 0 || t > 1) illegalArgument();
    threshold = t;
}
void PolygonMode::setCulling(jint m) {
    if (m < CULL_BACK || m > CULL_NONE) illegalArgument();
    culling = m;
}
void PolygonMode::setWinding(jint m) {
    if (m != WINDING_CCW && m != WINDING_CW) illegalArgument();
    winding = m;
}
void PolygonMode::setShading(jint m) {
    if (m != SHADE_FLAT && m != SHADE_SMOOTH) illegalArgument();
    shading = m;
}
void Fog::setMode(jint m) {
    if (m != EXPONENTIAL && m != LINEAR) illegalArgument();
    mode = m;
}
void Fog::setDensity(jfloat d) {
    if (d < 0) illegalArgument();
    density = d;
}
void Background::references(std::vector<Object3D*>& out) {
    Object3D::references(out);
    if (image != nullptr) out.push_back(image.get());
}
void Background::setImage(const Ref<Image2D>& i) {
    if (i != nullptr && i->format != Image2D::RGB && i->format != Image2D::RGBA) illegalArgument();
    image = i;
    if (i != nullptr) { cx = 0; cy = 0; cw = i->width; ch = i->height; }
}
void Background::setImageMode(jint x, jint y) {
    if ((x != BORDER && x != REPEAT) || (y != BORDER && y != REPEAT)) illegalArgument();
    modeX = x; modeY = y;
}
void Background::setCrop(jint x, jint y, jint w, jint h) {
    if (w < 0 || h < 0) illegalArgument();
    cx = x; cy = y; cw = w; ch = h;
}
void Appearance::references(std::vector<Object3D*>& out) {
    Object3D::references(out);
    if (compositing != nullptr) out.push_back(compositing.get());
    if (fog != nullptr) out.push_back(fog.get());
    if (polygon != nullptr) out.push_back(polygon.get());
    if (material != nullptr) out.push_back(material.get());
    for (auto& t : textures) if (t != nullptr) out.push_back(t.get());
}
void Appearance::setLayer(jint l) {
    if (l < -63 || l > 63) outOfBounds();
    layer = l;
}
void Appearance::setTexture(jint index, const Ref<Texture2D>& t) {
    if (index < 0 || index >= TEXTURE_UNITS) outOfBounds();
    textures[index] = t;
}
Ref<Texture2D> Appearance::getTexture(jint index) {
    if (index < 0 || index >= TEXTURE_UNITS) outOfBounds();
    return textures[index];
}

// ---------------------------------------------------------------- vertex data

VertexArray::VertexArray(jint n, jint c, jint s) {
    if (n < 1 || n > 65535 || c < 2 || c > 4 || s < 1 || s > 2) illegalArgument();
    count = n; components = c; size = s;
    values.assign(static_cast<std::size_t>(n) * static_cast<std::size_t>(c), 0);
}
void VertexArray::check(jint first, jint n, jint length, jint s) {
    if (size != s) illegalState("");
    if (n < 0 || first < 0 || first + n > count) outOfBounds();
    if (length < n * components) illegalArgument();
}
void VertexArray::set(jint first, jint n, const Arr<jshort>& v) {
    if (v == nullptr) throwNullPointer();
    check(first, n, v.length(), 2);
    std::copy(v.raw(), v.raw() + n * components, values.begin() + first * components);
}
void VertexArray::set(jint first, jint n, const Arr<jbyte>& v) {
    if (v == nullptr) throwNullPointer();
    check(first, n, v.length(), 1);
    std::copy(v.raw(), v.raw() + n * components, values.begin() + first * components);
}
void VertexArray::get(jint first, jint n, const Arr<jshort>& v) {
    if (v == nullptr) throwNullPointer();
    check(first, n, v.length(), 2);
    for (jint i = 0; i < n * components; ++i) v[i] = values[static_cast<std::size_t>(first * components + i)];
}
void VertexArray::get(jint first, jint n, const Arr<jbyte>& v) {
    if (v == nullptr) throwNullPointer();
    check(first, n, v.length(), 1);
    for (jint i = 0; i < n * components; ++i) v[i] = static_cast<jbyte>(values[static_cast<std::size_t>(first * components + i)]);
}

void VertexBuffer::references(std::vector<Object3D*>& out) {
    Object3D::references(out);
    if (positions != nullptr) out.push_back(positions.get());
    if (normals != nullptr) out.push_back(normals.get());
    if (colors != nullptr) out.push_back(colors.get());
    for (auto& t : texCoords) if (t != nullptr) out.push_back(t.get());
}
jint VertexBuffer::count(const VertexArray* except) {
    const VertexArray* all[] = {positions.get(), normals.get(), colors.get(), texCoords[0].get(), texCoords[1].get()};
    for (const VertexArray* a : all) if (a != nullptr && a != except) return a->count;
    return 0;
}
void VertexBuffer::sameCount(const Ref<VertexArray>& a, const VertexArray* replaced) {
    const jint n = count(replaced);
    if (a != nullptr && n != 0 && a->count != n) illegalArgument();
}
void VertexBuffer::setPositions(const Ref<VertexArray>& a, jfloat scale, const Arr<jfloat>& bias) {
    if (a != nullptr && a->components != 3) illegalArgument();
    if (a != nullptr && bias != nullptr && bias.length() < 3) illegalArgument();
    sameCount(a, positions.get());
    positions = a;
    posScale = scale;
    for (int i = 0; i < 3; ++i) posBias[i] = bias != nullptr ? bias[i] : 0.0f;
}
void VertexBuffer::setTexCoords(jint index, const Ref<VertexArray>& a, jfloat scale, const Arr<jfloat>& bias) {
    if (index < 0 || index >= Appearance::TEXTURE_UNITS) outOfBounds();
    if (a != nullptr && a->components != 2 && a->components != 3) illegalArgument();
    if (a != nullptr && bias != nullptr && bias.length() < a->components) illegalArgument();
    sameCount(a, texCoords[index].get());
    texCoords[index] = a;
    texScale[index] = scale;
    for (int i = 0; i < 3; ++i) texBias[index][i] = (bias != nullptr && a != nullptr && i < a->components) ? bias[i] : 0.0f;
}
void VertexBuffer::setNormals(const Ref<VertexArray>& a) {
    if (a != nullptr && a->components != 3) illegalArgument();
    sameCount(a, normals.get());
    normals = a;
}
void VertexBuffer::setColors(const Ref<VertexArray>& a) {
    if (a != nullptr && (a->size != 1 || (a->components != 3 && a->components != 4))) illegalArgument();
    sameCount(a, colors.get());
    colors = a;
}
Ref<VertexArray> VertexBuffer::getTexCoords(jint index, const Arr<jfloat>&) {
    if (index < 0 || index >= Appearance::TEXTURE_UNITS) outOfBounds();
    return texCoords[index];
}

void IndexBuffer::getIndices(const Arr<jint>& out) {
    if (out == nullptr) throwNullPointer();
    if (out.length() < indexCount) illegalArgument();
}
void TriangleStripArray::build(const std::vector<std::uint32_t>& indices, const std::vector<jint>& lengths) {
    jint total = 0;
    std::size_t at = 0;
    triangles.clear();
    for (jint len : lengths) {
        for (jint k = 0; k + 2 < len; ++k) {
            const std::uint32_t a = indices[at + static_cast<std::size_t>(k)], b = indices[at + static_cast<std::size_t>(k) + 1],
                                c = indices[at + static_cast<std::size_t>(k) + 2];
            if (k % 2 == 0) triangles.insert(triangles.end(), {a, b, c});
            else triangles.insert(triangles.end(), {b, a, c});  // keep the strip's winding
        }
        at += static_cast<std::size_t>(len);
        total += len;
    }
    indexCount = total;
}
namespace {
jint stripTotal(const Arr<jint>& lengths) {
    if (lengths == nullptr) throwNullPointer();
    if (lengths.length() == 0) illegalArgument();
    jint n = 0;
    for (jint i = 0; i < lengths.length(); ++i) {
        if (lengths[i] < 3) illegalArgument();
        n += lengths[i];
    }
    return n;
}
} // namespace
TriangleStripArray::TriangleStripArray(jint first, const Arr<jint>& lengths) {
    const jint n = stripTotal(lengths);
    if (first < 0 || first + n > 65536) outOfBounds();
    std::vector<std::uint32_t> idx(static_cast<std::size_t>(n));
    for (jint i = 0; i < n; ++i) idx[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(first + i);
    build(idx, std::vector<jint>(lengths.raw(), lengths.raw() + lengths.length()));
}
TriangleStripArray::TriangleStripArray(const Arr<jint>& indices, const Arr<jint>& lengths) {
    if (indices == nullptr) throwNullPointer();
    const jint n = stripTotal(lengths);
    if (indices.length() < n) illegalArgument();
    for (jint i = 0; i < n; ++i) if (indices[i] < 0 || indices[i] > 65535) illegalArgument();
    std::vector<std::uint32_t> idx(indices.raw(), indices.raw() + n);
    build(idx, std::vector<jint>(lengths.raw(), lengths.raw() + lengths.length()));
}

// ---------------------------------------------------------------- meshes, sprites

Mesh::Mesh(const Ref<VertexBuffer>& v, const Ref<IndexBuffer>& s, const Ref<Appearance>& a) {
    if (v == nullptr || s == nullptr) throwNullPointer();
    vertices = v;
    submeshes = {s};
    appearances = {a};
}
Mesh::Mesh(const Ref<VertexBuffer>& v, const Arr<Ref<IndexBuffer>>& s, const Arr<Ref<Appearance>>& a) {
    if (v == nullptr || s == nullptr) throwNullPointer();
    if (s.length() == 0 || (a != nullptr && a.length() < s.length())) illegalArgument();
    for (jint i = 0; i < s.length(); ++i) if (s[i] == nullptr) throwNullPointer();
    vertices = v;
    for (jint i = 0; i < s.length(); ++i) {
        submeshes.push_back(s[i]);
        appearances.push_back(a != nullptr ? a[i] : Ref<Appearance>());
    }
}
void Mesh::references(std::vector<Object3D*>& out) {
    Node::references(out);
    out.push_back(vertices.get());
    for (std::size_t i = 0; i < submeshes.size(); ++i) {
        out.push_back(submeshes[i].get());
        if (appearances[i] != nullptr) out.push_back(appearances[i].get());
    }
}
void Mesh::setAppearance(jint index, const Ref<Appearance>& a) {
    if (index < 0 || index >= static_cast<jint>(appearances.size())) outOfBounds();
    appearances[static_cast<std::size_t>(index)] = a;
}
Ref<Appearance> Mesh::getAppearance(jint index) {
    if (index < 0 || index >= static_cast<jint>(appearances.size())) outOfBounds();
    return appearances[static_cast<std::size_t>(index)];
}
Ref<IndexBuffer> Mesh::getIndexBuffer(jint index) {
    if (index < 0 || index >= static_cast<jint>(submeshes.size())) outOfBounds();
    return submeshes[static_cast<std::size_t>(index)];
}
void MorphingMesh::references(std::vector<Object3D*>& out) {
    Mesh::references(out);
    for (auto& t : targets) out.push_back(t.get());
}
void SkinnedMesh::references(std::vector<Object3D*>& out) {
    Mesh::references(out);
    if (skeleton != nullptr) out.push_back(skeleton.get());
}
Sprite3D::Sprite3D(jboolean s, const Ref<Image2D>& i, const Ref<Appearance>& a) {
    setImage(i);
    scaled = s;
    appearance = a;
}
void Sprite3D::references(std::vector<Object3D*>& out) {
    Node::references(out);
    if (image != nullptr) out.push_back(image.get());
    if (appearance != nullptr) out.push_back(appearance.get());
}
void Sprite3D::setImage(const Ref<Image2D>& i) {
    if (i == nullptr) throwNullPointer();
    image = i; cx = 0; cy = 0; cw = i->width; ch = i->height;
}

// ---------------------------------------------------------------- animation objects

KeyframeSequence::KeyframeSequence(jint n, jint c, jint i) {
    if (n < 1 || c < 1 || i < LINEAR || i > STEP) illegalArgument();
    keyframes = n; components = c; interpolation = i; last = n - 1;
}
void KeyframeSequence::setKeyframe(jint index, jint time, const Arr<jfloat>& value) {
    if (value == nullptr) throwNullPointer();
    if (index < 0 || index >= keyframes) outOfBounds();
    if (time < 0 || value.length() < components) illegalArgument();
}
void KeyframeSequence::setValidRange(jint f, jint l) {
    if (f < 0 || f >= keyframes || l < 0 || l >= keyframes) outOfBounds();
    first = f; last = l;
}
void KeyframeSequence::setDuration(jint d) {
    if (d <= 0) illegalArgument();
    duration = d;
}
void KeyframeSequence::setRepeatMode(jint m) {
    if (m != CONSTANT && m != LOOP) illegalArgument();
    repeat = m;
}
void AnimationController::setActiveInterval(jint s, jint e) {
    if (s > e) illegalArgument();
    start = s; end = e;
}
void AnimationController::setWeight(jfloat w) {
    if (w < 0) illegalArgument();
    weight = w;
}
AnimationTrack::AnimationTrack(const Ref<KeyframeSequence>& s, jint p) {
    if (s == nullptr) throwNullPointer();
    if (p < ALPHA || p > VISIBILITY) illegalArgument();
    sequence = s; property = p;
}
void AnimationTrack::references(std::vector<Object3D*>& out) {
    Object3D::references(out);
    if (sequence != nullptr) out.push_back(sequence.get());
    if (controller != nullptr) out.push_back(controller.get());
}

// ---------------------------------------------------------------- Loader

namespace {
struct LoadError {
    std::string message;
    bool io;  // an IOException with this message (else the adapter's RuntimeException: "invalid M3G data")
};
[[noreturn]] void ioError(const char* m) { throw LoadError{m, true}; }
[[noreturn]] void badData(const char* m) { throw LoadError{m, false}; }

struct In {
    const std::uint8_t* b;
    std::size_t p, end;
    void need(long long n) const { if (n < 0 || p + static_cast<std::size_t>(n) > end) badData("truncated"); }
    int u8() { need(1); return b[p++]; }
    bool boolean() { const int v = u8(); if (v > 1) badData("boolean"); return v == 1; }
    int u16() { need(2); const int v = b[p] | (b[p + 1] << 8); p += 2; return v; }
    std::int32_t i32() {
        need(4);
        const std::uint32_t v = b[p] | (b[p + 1] << 8) | (b[p + 2] << 16) | (static_cast<std::uint32_t>(b[p + 3]) << 24);
        p += 4;
        return static_cast<std::int32_t>(v);
    }
    float f32() { const std::int32_t v = i32(); float f; std::memcpy(&f, &v, 4); return f; }
    void skip(long long n) { need(n); p += static_cast<std::size_t>(n); }
    std::int32_t rgb() { const int r = u8(), g = u8(), bl = u8(); return (r << 16) | (g << 8) | bl; }
    std::int32_t rgba() { const std::int32_t c = rgb(); return static_cast<std::int32_t>((static_cast<std::uint32_t>(u8()) << 24) | static_cast<std::uint32_t>(c)); }
    std::int32_t count(long long unit) {
        const std::int32_t n = i32();
        if (n < 0 || static_cast<long long>(n) * unit > static_cast<long long>(end - p)) badData("count");
        return n;
    }
};

using Objects = std::vector<Ref<Object3D>>;  // index 0 null; the header slot is null too

template<class T> Ref<T> ref(In& f, const Objects& objects) {
    const std::int32_t i = f.i32();
    if (i == 0) return nullptr;
    if (i < 0 || i >= static_cast<std::int32_t>(objects.size())) badData("reference");
    const Ref<Object3D>& o = objects[static_cast<std::size_t>(i)];
    T* t = o == nullptr ? nullptr : dynamic_cast<T*>(o.get());
    if (t == nullptr) badData("reference type");
    return Ref<T>(t);
}

void object3d(Object3D& o, In& f, const Objects& objects) {
    o.userID = f.i32();
    std::int32_t n = f.count(4);
    for (std::int32_t i = 0; i < n; ++i) {
        Ref<AnimationTrack> t = ref<AnimationTrack>(f, objects);
        if (t == nullptr) badData("track");
        o.tracks.push_back(t);
    }
    n = f.count(8);
    for (std::int32_t i = 0; i < n; ++i) {
        f.i32();
        f.skip(f.count(1));
    }
}
void transformable(Transformable& o, In& f, const Objects& objects) {
    object3d(o, f, objects);
    if (f.boolean()) {
        o.tx = f.f32(); o.ty = f.f32(); o.tz = f.f32();
        o.sx = f.f32(); o.sy = f.f32(); o.sz = f.f32();
        o.angle = f.f32(); o.ax = f.f32(); o.ay = f.f32(); o.az = f.f32();
    }
    if (f.boolean())
        for (float& e : o.matrix->m) e = f.f32();
}
void node(Node& o, In& f, const Objects& objects) {
    transformable(o, f, objects);
    o.rendering = f.boolean();
    o.picking = f.boolean();
    o.alpha = static_cast<float>(f.u8()) / 255.0f;
    o.scope = f.i32();
    if (f.boolean()) {
        f.u8(); f.u8();
        ref<Node>(f, objects);
        ref<Node>(f, objects);
    }
}
void group(Group& o, In& f, const Objects& objects) {
    node(o, f, objects);
    const std::int32_t n = f.count(4);
    for (std::int32_t i = 0; i < n; ++i) {
        Ref<Node> c = ref<Node>(f, objects);
        if (c == nullptr || c->parent != nullptr || c.get() == &o) badData("child");
        c->parent = &o;
        o.children.push_back(c);
    }
}
void mesh(Mesh& o, In& f, const Objects& objects) {
    node(o, f, objects);
    o.vertices = ref<VertexBuffer>(f, objects);
    const std::int32_t n = f.count(8);
    if (o.vertices == nullptr || n == 0) badData("mesh");
    for (std::int32_t i = 0; i < n; ++i) {
        Ref<IndexBuffer> s = ref<IndexBuffer>(f, objects);
        if (s == nullptr) badData("submesh");
        o.submeshes.push_back(s);
        o.appearances.push_back(ref<Appearance>(f, objects));
    }
}

Ref<Object3D> object(int type, In& f, const Objects& objects) {
    switch (type) {
        case 0: {
            const int major = f.u8(), minor = f.u8();
            if (major != 1 || minor != 0) ioError("version");
            f.boolean(); f.i32(); f.i32();
            while (f.u8() != 0) {}
            return nullptr;  // the header (its slot stays null)
        }
        case 1: {
            auto o = jnew<AnimationController>();
            object3d(*o, f, objects);
            o->speed = f.f32(); o->weight = f.f32(); o->start = f.i32(); o->end = f.i32(); o->refSequence = f.f32(); o->refWorld = f.i32();
            return o;
        }
        case 2: {
            auto o = jnew<AnimationTrack>();
            object3d(*o, f, objects);
            o->sequence = ref<KeyframeSequence>(f, objects);
            o->controller = ref<AnimationController>(f, objects);
            o->property = f.i32();
            if (o->sequence == nullptr) badData("track");
            return o;
        }
        case 3: {
            auto o = jnew<Appearance>();
            object3d(*o, f, objects);
            o->layer = static_cast<std::int8_t>(f.u8());
            o->compositing = ref<CompositingMode>(f, objects);
            o->fog = ref<Fog>(f, objects);
            o->polygon = ref<PolygonMode>(f, objects);
            o->material = ref<Material>(f, objects);
            const std::int32_t n = f.count(4);
            for (std::int32_t i = 0; i < n; ++i) {
                Ref<Texture2D> t = ref<Texture2D>(f, objects);
                if (i < Appearance::TEXTURE_UNITS) o->textures[i] = t;
            }
            return o;
        }
        case 4: {
            auto o = jnew<Background>();
            object3d(*o, f, objects);
            o->color = f.rgba();
            o->image = ref<Image2D>(f, objects);
            o->modeX = f.u8(); o->modeY = f.u8();
            o->cx = f.i32(); o->cy = f.i32(); o->cw = f.i32(); o->ch = f.i32();
            o->depthClear = f.boolean(); o->colorClear = f.boolean();
            return o;
        }
        case 5: {
            auto o = jnew<Camera>();
            node(*o, f, objects);
            o->projection = f.u8();
            if (o->projection == Camera::GENERIC) {
                for (float& e : o->generic->m) e = f.f32();
            } else {
                o->fovy = f.f32(); o->aspect = f.f32(); o->nearZ = f.f32(); o->farZ = f.f32();
            }
            return o;
        }
        case 6: {
            auto o = jnew<CompositingMode>();
            object3d(*o, f, objects);
            o->depthTest = f.boolean(); o->depthWrite = f.boolean(); o->colorWrite = f.boolean(); o->alphaWrite = f.boolean();
            o->blending = f.u8(); o->threshold = static_cast<float>(f.u8()) / 255.0f; o->offsetFactor = f.f32(); o->offsetUnits = f.f32();
            return o;
        }
        case 7: {
            auto o = jnew<Fog>();
            object3d(*o, f, objects);
            o->color = f.rgb();
            o->mode = f.u8();
            if (o->mode == Fog::EXPONENTIAL) o->density = f.f32();
            else { o->nearZ = f.f32(); o->farZ = f.f32(); }
            return o;
        }
        case 8: {
            auto o = jnew<PolygonMode>();
            object3d(*o, f, objects);
            o->culling = f.u8(); o->shading = f.u8(); o->winding = f.u8();
            o->twoSided = f.boolean(); o->localCamera = f.boolean(); o->perspective = f.boolean();
            return o;
        }
        case 9: {
            auto o = jnew<Group>();
            group(*o, f, objects);
            return o;
        }
        case 10: {
            auto o = jnew<Image2D>();
            object3d(*o, f, objects);
            o->format = f.u8();
            o->mutableImage = f.boolean();
            o->width = f.i32();
            o->height = f.i32();
            if (!o->mutableImage) {
                const std::int32_t pn = f.count(1);
                const std::uint8_t* pal = f.b + f.p;
                f.skip(pn);
                const std::int32_t xn = f.count(1);
                const std::uint8_t* px = f.b + f.p;
                f.skip(xn);
                const int fmt = o->format >= Image2D::ALPHA && o->format <= Image2D::RGBA ? o->format : Image2D::RGB;
                const int bpp = bytesPerPixel(fmt);
                const long long n = static_cast<long long>(std::max(0, o->width)) * std::max(0, o->height);
                if (n > 0 && n <= (1 << 24)) {
                    o->pixels.assign(static_cast<std::size_t>(n), 0xFFFFFFFFu);
                    for (long long k = 0; k < n; ++k) {
                        if (pn > 0) {
                            if (k < xn && px[k] * bpp + bpp <= pn) o->pixels[static_cast<std::size_t>(k)] = pixelOf(fmt, pal + px[k] * bpp);
                        } else if ((k + 1) * bpp <= xn) {
                            o->pixels[static_cast<std::size_t>(k)] = pixelOf(fmt, px + k * bpp);
                        }
                    }
                }
            }
            return o;
        }
        case 11: {
            auto o = jnew<TriangleStripArray>();
            object3d(*o, f, objects);
            const int enc = f.u8();
            std::vector<std::uint32_t> idx;
            std::int32_t start = 0;
            switch (enc) {
                case 0: start = f.i32(); break;
                case 1: start = f.u8(); break;
                case 2: start = f.u16(); break;
                case 128: { const std::int32_t n = f.count(4); for (std::int32_t i = 0; i < n; ++i) idx.push_back(static_cast<std::uint32_t>(f.i32())); break; }
                case 129: { const std::int32_t n = f.count(1); for (std::int32_t i = 0; i < n; ++i) idx.push_back(static_cast<std::uint32_t>(f.u8())); break; }
                case 130: { const std::int32_t n = f.count(2); for (std::int32_t i = 0; i < n; ++i) idx.push_back(static_cast<std::uint32_t>(f.u16())); break; }
                default: badData("index encoding");
            }
            const std::int32_t n = f.count(4);
            std::vector<jint> lengths;
            jint total = 0;
            for (std::int32_t i = 0; i < n; ++i) {
                lengths.push_back(f.i32());
                total += lengths.back();
            }
            if (enc < 128)
                for (jint i = 0; i < total; ++i) idx.push_back(static_cast<std::uint32_t>(start + i));
            // drawing only: strips that run past the indices are dropped
            std::vector<jint> usable;
            std::size_t have = idx.size(), used = 0;
            for (jint len : lengths) {
                if (len < 0 || used + static_cast<std::size_t>(len) > have) break;
                usable.push_back(len);
                used += static_cast<std::size_t>(len);
            }
            o->build(idx, usable);
            o->indexCount = total;
            return o;
        }
        case 12: {
            auto o = jnew<Light>();
            node(*o, f, objects);
            o->c = f.f32(); o->l = f.f32(); o->q = f.f32();
            o->color = f.rgb(); o->mode = f.u8(); o->intensity = f.f32(); o->spotAngle = f.f32(); o->spotExponent = f.f32();
            return o;
        }
        case 13: {
            auto o = jnew<Material>();
            object3d(*o, f, objects);
            o->ambient = f.rgb(); o->diffuse = f.rgba(); o->emissive = f.rgb(); o->specular = f.rgb();
            o->shininess = f.f32(); o->tracking = f.boolean();
            return o;
        }
        case 14: {
            auto o = jnew<Mesh>();
            mesh(*o, f, objects);
            return o;
        }
        case 15: {
            auto o = jnew<MorphingMesh>();
            mesh(*o, f, objects);
            const std::int32_t n = f.count(8);
            for (std::int32_t i = 0; i < n; ++i) {
                o->targets.push_back(ref<VertexBuffer>(f, objects));
                o->weights.push_back(f.f32());
            }
            return o;
        }
        case 16: {
            auto o = jnew<SkinnedMesh>();
            mesh(*o, f, objects);
            o->skeleton = ref<Group>(f, objects);
            const std::int32_t n = f.count(16);
            for (std::int32_t i = 0; i < n; ++i) { ref<Node>(f, objects); f.i32(); f.i32(); f.i32(); }
            return o;
        }
        case 17: {
            auto o = jnew<Texture2D>();
            transformable(*o, f, objects);
            o->image = ref<Image2D>(f, objects);
            if (o->image == nullptr) badData("texture image");
            o->blendColor = f.rgb(); o->blending = f.u8(); o->wrapS = f.u8(); o->wrapT = f.u8();
            o->levelFilter = f.u8(); o->imageFilter = f.u8();
            return o;
        }
        case 18: {
            auto o = jnew<Sprite3D>();
            node(*o, f, objects);
            o->image = ref<Image2D>(f, objects);
            o->appearance = ref<Appearance>(f, objects);
            o->scaled = f.boolean(); o->cx = f.i32(); o->cy = f.i32(); o->cw = f.i32(); o->ch = f.i32();
            return o;
        }
        case 19: {
            auto o = jnew<KeyframeSequence>();
            object3d(*o, f, objects);
            o->interpolation = f.u8(); o->repeat = f.u8();
            const int enc = f.u8();
            o->duration = f.i32(); o->first = f.i32(); o->last = f.i32();
            o->components = f.i32(); o->keyframes = f.i32();
            if (o->components < 0 || o->keyframes < 0) badData("keyframes");
            const long long c = o->components, k = o->keyframes;
            const long long size = enc == 0 ? k * (4 + 4 * c) : enc == 1 ? 8 * c + k * (4 + c) : enc == 2 ? 8 * c + k * (4 + 2 * c) : -1;
            if (size < 0 || size > static_cast<long long>(f.end - f.p)) badData("keyframe data");
            f.skip(size);
            return o;
        }
        case 20: {
            auto o = jnew<VertexArray>();
            object3d(*o, f, objects);
            o->size = f.u8(); o->components = f.u8();
            const int enc = f.u8();
            o->count = f.u16();
            if (o->size < 1 || o->size > 2) badData("vertex size");
            const long long n = static_cast<long long>(o->count) * o->components;
            f.need(n * o->size);
            o->values.resize(static_cast<std::size_t>(n));
            std::vector<int> prev(static_cast<std::size_t>(std::max(0, o->components)), 0);
            for (long long i = 0; i < n; ++i) {
                int v = o->size == 1 ? static_cast<std::int8_t>(f.u8()) : static_cast<std::int16_t>(f.u16());
                if (enc == 1) {  // deltas from the previous vertex, wrapping at the component size
                    int& p = prev[static_cast<std::size_t>(i % o->components)];
                    v = o->size == 1 ? static_cast<std::int8_t>(p + v) : static_cast<std::int16_t>(p + v);
                    p = v;
                }
                o->values[static_cast<std::size_t>(i)] = static_cast<std::int16_t>(v);
            }
            return o;
        }
        case 21: {
            auto o = jnew<VertexBuffer>();
            object3d(*o, f, objects);
            o->defaultColor = f.rgba();
            o->positions = ref<VertexArray>(f, objects);
            for (float& b : o->posBias) b = f.f32();
            o->posScale = f.f32();
            o->normals = ref<VertexArray>(f, objects);
            o->colors = ref<VertexArray>(f, objects);
            const std::int32_t n = f.count(20);
            for (std::int32_t i = 0; i < n; ++i) {
                Ref<VertexArray> t = ref<VertexArray>(f, objects);
                float bias[3];
                for (float& b : bias) b = f.f32();
                const float scale = f.f32();
                if (i < Appearance::TEXTURE_UNITS) {
                    o->texCoords[i] = t;
                    o->texScale[i] = scale;
                    std::memcpy(o->texBias[i], bias, sizeof bias);
                }
            }
            return o;
        }
        case 22: {
            auto o = jnew<World>();
            group(*o, f, objects);
            o->camera = ref<Camera>(f, objects);
            o->background = ref<Background>(f, objects);
            return o;
        }
        case 255: ioError("external references are not supported");
        default: {
            static std::string message;
            message = "unknown object type " + std::to_string(type);
            ioError(message.c_str());
        }
    }
}

const std::uint8_t kIdent[12] = {0xAB, 0x4A, 0x53, 0x52, 0x31, 0x38, 0x34, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};

Arr<Ref<Object3D>> parse(const std::uint8_t* data, std::size_t length, std::size_t offset) {
    for (std::size_t i = 0; i < 12; ++i)
        if (offset + i >= length || data[offset + i] != kIdent[i]) ioError("not an M3G file");
    Objects objects(1);
    std::size_t p = offset + 12;
    while (p < length) {
        In s{data, p, length};
        const int compression = s.u8();
        const std::int32_t total = s.i32(), uncompressed = s.i32();
        if (total < 13 || p + static_cast<std::size_t>(total) > length) ioError("section length");
        std::vector<std::uint8_t> inflated;
        const std::uint8_t* body;
        if (compression == 0) {
            body = data + p + 9;
            if (uncompressed != total - 13) ioError("section length");
        } else if (compression == 1) {
            if (uncompressed < 0 || !inflateZlib(data + p + 9, static_cast<std::size_t>(total - 13), inflated) ||
                inflated.size() < static_cast<std::size_t>(uncompressed))
                ioError("section data");
            body = inflated.data();
        } else {
            ioError("compression");
        }
        In o{body, 0, static_cast<std::size_t>(uncompressed)};
        while (o.p < o.end) {
            const int type = o.u8();
            const std::int32_t len = o.i32();
            o.need(len);
            In f{body, o.p, o.p + static_cast<std::size_t>(len)};
            objects.push_back(object(type, f, objects));
            if (f.p != f.end) ioError("object length");
            o.p += static_cast<std::size_t>(len);
        }
        p += static_cast<std::size_t>(total);
    }
    std::vector<Object3D*> refs;
    for (std::size_t i = 1; i < objects.size(); ++i)
        if (objects[i] != nullptr) objects[i]->references(refs);
    std::vector<Ref<Object3D>> roots;
    for (std::size_t i = 1; i < objects.size(); ++i)
        if (objects[i] != nullptr && std::find(refs.begin(), refs.end(), objects[i].get()) == refs.end()) roots.push_back(objects[i]);
    Arr<Ref<Object3D>> out = Arr<Ref<Object3D>>::make(static_cast<jint>(roots.size()));
    for (std::size_t i = 0; i < roots.size(); ++i) out[static_cast<jint>(i)] = roots[i];
    return out;
}
} // namespace

Arr<Ref<Object3D>> Loader::load(const Arr<jbyte>& data, jint offset) {
    if (data == nullptr) throwNullPointer();
    if (offset < 0 || offset >= data.length()) outOfBounds();
    try {
        return parse(reinterpret_cast<const std::uint8_t*>(data.raw()), static_cast<std::size_t>(data.length()), static_cast<std::size_t>(offset));
    } catch (const LoadError& e) {
        throwJava("java.io.IOException", e.io ? e.message : "invalid M3G data");
    }
}
Arr<Ref<Object3D>> Loader::load(const Ref<String>& name) {
    if (name == nullptr) throwNullPointer();
    std::string path = jutf8(name);
    if (!path.empty() && path[0] == '/') path.erase(0, 1);
    std::vector<std::uint8_t> bytes;
    if (!hostReadResource(path, bytes)) throwJava("java.io.IOException", "missing resource " + path);
    Arr<jbyte> a = Arr<jbyte>::make(static_cast<jint>(bytes.size()));
    if (!bytes.empty()) std::memcpy(a.raw(), bytes.data(), bytes.size());
    return load(a, 0);
}

// ---------------------------------------------------------------- Graphics3D (checks; drawing in m3g_render.cpp)

Ref<Graphics3D> Graphics3D::getInstance() {
    static Ref<Graphics3D> instance = jnew<Graphics3D>();
    return instance;
}
void Graphics3D::bindTarget(const Ref<Object>& t, jboolean depth, jint) {
    if (t == nullptr) throwNullPointer();
    if (dynamic_cast<Graphics*>(t.get()) == nullptr && dynamic_cast<Image2D*>(t.get()) == nullptr) illegalArgument();
    if (target != nullptr) illegalState("already bound");
    target = t;
    depthBuffer = depth;
    renderBegin(*this);
}
void Graphics3D::releaseTarget() {
    if (target != nullptr) renderEnd(*this);
    target = nullptr;
}
void Graphics3D::setViewport(jint x, jint y, jint w, jint h) {
    if (w <= 0 || h <= 0) illegalArgument();
    viewX = x; viewY = y; viewW = w; viewH = h; viewportSet = true;
}
void Graphics3D::setDepthRange(jfloat n, jfloat f) {
    if (n < 0 || n > 1 || f < 0 || f > 1) illegalArgument();
    depthNear = n; depthFar = f;
}
void Graphics3D::clear(const Ref<Background>& b) {
    if (target == nullptr) illegalState("not bound");
    renderClear(*this, b.get());
}
void Graphics3D::render(const Ref<World>& w) {
    if (w == nullptr) throwNullPointer();
    if (target == nullptr) illegalState("not bound");
    renderClear(*this, w->background.get());  // no background: cleared to black
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    renderNode(*this, *w.get(), identity);
}
void Graphics3D::render(const Ref<Node>& n, const Ref<Transform>& t) {
    if (n == nullptr) throwNullPointer();
    if (target == nullptr) illegalState("not bound");
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    renderNode(*this, *n.get(), t != nullptr ? t->m : identity);
}
void Graphics3D::render(const Ref<VertexBuffer>& v, const Ref<IndexBuffer>& i, const Ref<Appearance>& a, const Ref<Transform>& t, jint) {
    if (v == nullptr || i == nullptr || a == nullptr) throwNullPointer();
    if (target == nullptr) illegalState("not bound");
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    renderImmediate(*this, *v.get(), *i.get(), *a.get(), t != nullptr ? t->m : identity);
}
void Graphics3D::setCamera(const Ref<Camera>& c, const Ref<Transform>& t) {
    camera = c;
    cameraTransform = t != nullptr ? jnew<Transform>(t) : jnew<Transform>();
}
jint Graphics3D::addLight(const Ref<Light>& l, const Ref<Transform>& t) {
    if (l == nullptr) throwNullPointer();
    lights.push_back({l, t != nullptr ? jnew<Transform>(t) : jnew<Transform>()});
    return static_cast<jint>(lights.size()) - 1;
}

} // namespace m3g
} // namespace j2me
