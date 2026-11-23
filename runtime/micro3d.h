// Mascot Capsule v3 (com.mascotcapsule.micro3d.v3) for the translated games: the fixed-point math
// (4096 = 1.0, 4096 = a full turn), the .mbac models and .mtra animations, and a software renderer.
// The math and every value a game can read back are the same as the oracle's Java adapter
// (oracle/adapter/com/mascotcapsule/micro3d/v3); drawing exists only here.
//
// The types live in j2me::micro3d (M3G also has a Graphics3D and a Light) and are visible in j2me
// for the generated code, which includes this header when a game imports the package.
#pragma once
#include "midp.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace j2me {
namespace micro3d {

struct Util3D {
    static jint sin(jint a);
    static jint cos(jint a);
    static jint sqrt(jint x);
};

struct Vector3D : Object {
    jint x = 0, y = 0, z = 0;
    Vector3D() = default;
    explicit Vector3D(const Ref<Vector3D>& v);
    Vector3D(jint x_, jint y_, jint z_) : x(x_), y(y_), z(z_) {}
    void set(const Ref<Vector3D>& v);
    void set(jint x_, jint y_, jint z_) { x = x_; y = y_; z = z_; }
    void setX(jint v) { x = v; }
    void setY(jint v) { y = v; }
    void setZ(jint v) { z = v; }
    jint getX() { return x; }
    jint getY() { return y; }
    jint getZ() { return z; }
    void unit();
    jint innerProduct(const Ref<Vector3D>& v);
    static jint innerProduct(const Ref<Vector3D>& a, const Ref<Vector3D>& b);
    void outerProduct(const Ref<Vector3D>& v);
    static Ref<Vector3D> outerProduct(const Ref<Vector3D>& a, const Ref<Vector3D>& b);
};

struct AffineTrans : Object {
    jint m00 = 0, m01 = 0, m02 = 0, m03 = 0, m10 = 0, m11 = 0, m12 = 0, m13 = 0, m20 = 0, m21 = 0, m22 = 0, m23 = 0;
    AffineTrans() = default;
    explicit AffineTrans(const Arr<jint>& a) { set(a); }
    AffineTrans(const Arr<jint>& a, jint offset) { set(a, offset); }
    explicit AffineTrans(const Arr<Arr<jint>>& a) { set(a); }
    explicit AffineTrans(const Ref<AffineTrans>& a) { set(a); }
    AffineTrans(jint a00, jint a01, jint a02, jint a03, jint a10, jint a11, jint a12, jint a13, jint a20, jint a21, jint a22, jint a23) {
        set(a00, a01, a02, a03, a10, a11, a12, a13, a20, a21, a22, a23);
    }
    void set(const Ref<AffineTrans>& a);
    void set(const Arr<jint>& a) { set(a, 0); }
    void set(const Arr<jint>& a, jint o);
    void set(const Arr<Arr<jint>>& a);
    void set(jint a00, jint a01, jint a02, jint a03, jint a10, jint a11, jint a12, jint a13, jint a20, jint a21, jint a22, jint a23);
    void get(const Arr<jint>& a) { get(a, 0); }
    void get(const Arr<jint>& a, jint o);
    void setElement(jint row, jint column, jint value);
    jint getElement(jint row, jint column);
    void setIdentity() { set(4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 4096, 0); }
    void rotationX(jint r);
    void rotationY(jint r);
    void rotationZ(jint r);
    void rotationV(const Ref<Vector3D>& v, jint r);
    void setRotation(const Ref<Vector3D>& v, jint r) { rotationV(v, r); }
    void setViewTrans(const Ref<Vector3D>& position, const Ref<Vector3D>& look, const Ref<Vector3D>& up);
    void lookAt(const Ref<Vector3D>& position, const Ref<Vector3D>& look, const Ref<Vector3D>& up) { setViewTrans(position, look, up); }
    void multiply(const Ref<AffineTrans>& a1, const Ref<AffineTrans>& a2);
    void multiply(const Ref<AffineTrans>& a);
    void mul(const Ref<AffineTrans>& a) { multiply(a); }
    void mul(const Ref<AffineTrans>& a1, const Ref<AffineTrans>& a2) { multiply(a1, a2); }
    Ref<Vector3D> transform(const Ref<Vector3D>& v);
    void transPoint(const Arr<jint>& src, jint srcOffset, const Arr<jint>& dst, jint dstOffset, jint count);
};

struct Model;   // a parsed .mbac (micro3d_render.cpp)
struct Motion;  // a parsed .mtra
struct Texture;
struct Figure;
struct FigureLayout;
struct Effect3D;
struct Graphics3D;
std::shared_ptr<Model> parseModel(const std::vector<std::uint8_t>& data);
std::shared_ptr<Motion> parseMotion(const std::vector<std::uint8_t>& data, std::vector<jint>& frames);
void decodeTexture(Texture& texture, const std::vector<std::uint8_t>& bmp);
void beginFrame(Graphics3D& g);
void queueFigure(Graphics3D& g, Figure& figure, jint x, jint y, FigureLayout& layout, Effect3D& effect);
void queuePrimitives(Graphics3D& g, const Ref<Texture>& texture, jint x, jint y, FigureLayout& layout, Effect3D& effect,
                     jint command, jint numPrimitives, const Arr<jint>& vertexCoords, const Arr<jint>& normals,
                     const Arr<jint>& textureCoords, const Arr<jint>& colors);
void drawPending(Graphics3D& g);

struct ActionTable : Object {
    std::vector<jint> frames;            // per action, whole frames (getNumFrame is 16.16)
    std::shared_ptr<Motion> motion;      // the bone animation, for drawing
    explicit ActionTable(const Arr<jbyte>& b);
    explicit ActionTable(const Ref<String>& name);
    void dispose() {}
    jint getNumActions() { return static_cast<jint>(frames.size()); }
    jint getNumAction() { return getNumActions(); }
    jint getNumFrame(jint action);
    jint getNumFrames(jint action) { return getNumFrame(action); }
};

struct Texture : Object {
    bool forModel = false;
    jint width = 0, height = 0;
    std::uint64_t serial = 0;             // unique per decoded texture (hd3d.h: a host's GPU copy)
    std::vector<std::uint8_t> index;      // 8-bit palette indices, top row first
    std::uint32_t palette[256] = {};      // 0xAARRGGBB
    Texture(const Arr<jbyte>& b, jboolean isForModel);
    Texture(const Ref<String>& name, jboolean isForModel);
    void dispose() {}
};

struct Figure : Object {
    std::shared_ptr<Model> model;
    Arr<Ref<Texture>> textures;
    jint selected = 0, pattern = 0, patternCount = 0;
    Ref<ActionTable> act;                 // the posture: action table, action, 16.16 frame
    jint action = 0, frame = 0;
    explicit Figure(const Arr<jbyte>& b);
    explicit Figure(const Ref<String>& name);
    void dispose() {}
    void setPosture(const Ref<ActionTable>& a, jint actionIndex, jint frameValue);
    Ref<Texture> getTexture();
    void setTexture(const Ref<Texture>& t);
    void setTexture(const Arr<Ref<Texture>>& t);
    jint getNumTextures() { return textures == nullptr ? 0 : textures.length(); }
    void selectTexture(jint index);
    jint getNumPattern();
    void setPattern(jint index) { pattern = index; }
};

struct FigureLayout : Object {
    Arr<Ref<AffineTrans>> trans;
    jint selected = 0, scaleX = 512, scaleY = 512, centerX = 0, centerY = 0, nearZ = 0, farZ = 0, angle = 0, width = 0, height = 0;
    jint projection = 0; // 0 parallel scale, 1 parallel size, 2 perspective angle, 3 perspective width/height
    FigureLayout() = default;
    FigureLayout(const Ref<AffineTrans>& t, jint sx, jint sy, jint cx, jint cy) { setAffineTrans(t); setScale(sx, sy); setCenter(cx, cy); }
    Ref<AffineTrans> getAffineTrans() { return trans == nullptr ? nullptr : trans[selected]; }
    void setAffineTrans(const Ref<AffineTrans>& t);
    void setAffineTrans(const Arr<Ref<AffineTrans>>& t) { setAffineTransArray(t); }
    void setAffineTransArray(const Arr<Ref<AffineTrans>>& t);
    void selectAffineTrans(jint index);
    jint getScaleX() { return scaleX; }
    jint getScaleY() { return scaleY; }
    void setScale(jint sx, jint sy) { scaleX = sx; scaleY = sy; projection = 0; }
    jint getParallelWidth() { return width; }
    jint getParallelHeight() { return height; }
    void setParallelSize(jint w, jint h) { width = w; height = h; projection = 1; }
    jint getCenterX() { return centerX; }
    jint getCenterY() { return centerY; }
    void setCenter(jint cx, jint cy) { centerX = cx; centerY = cy; }
    void setPerspective(jint zNear, jint zFar, jint a) { nearZ = zNear; farZ = zFar; angle = a; projection = 2; }
    void setPerspective(jint zNear, jint zFar, jint w, jint h) { nearZ = zNear; farZ = zFar; width = w; height = h; projection = 3; }
};

struct Light : Object {
    Ref<Vector3D> direction = jnew<Vector3D>(0, 0, 4096);
    jint dirIntensity = 4096, ambIntensity = 0;
    Light() = default;
    Light(const Ref<Vector3D>& dir, jint d, jint a);
    jint getDirIntensity() { return dirIntensity; }
    void setDirIntensity(jint p) { dirIntensity = p; }
    jint getAmbIntensity() { return ambIntensity; }
    void setAmbIntensity(jint p) { ambIntensity = p; }
    Ref<Vector3D> getDirection() { return direction; }
    void setDirection(const Ref<Vector3D>& v);
};

struct Effect3D : Object {
    static constexpr jint NORMAL_SHADING = 0, TOON_SHADING = 1;
    Ref<Light> light;
    jint shading = 0, toonThreshold = 0, toonHigh = 0, toonLow = 0;
    bool transparency = true;
    Ref<Texture> sphere;
    Effect3D() = default;
    Effect3D(const Ref<Light>& l, jint s, jboolean trans, const Ref<Texture>& tex) : light(l), transparency(trans), sphere(tex) { setShading(s); }
    Ref<Light> getLight() { return light; }
    void setLight(const Ref<Light>& l) { light = l; }
    jint getShading() { return shading; }
    jint getShadingType() { return shading; }
    void setShading(jint s);
    void setShadingType(jint s) { setShading(s); }
    jint getToonThreshold() { return toonThreshold; }
    jint getToonHigh() { return toonHigh; }
    jint getToonLow() { return toonLow; }
    void setToonParams(jint t, jint h, jint l) { toonThreshold = t; toonHigh = h; toonLow = l; }
    jboolean isSemiTransparentEnabled() { return transparency; }
    void setSemiTransparentEnabled(jboolean e) { transparency = e; }
    jboolean isTransparency() { return transparency; }
    void setTransparency(jboolean e) { transparency = e; }
    Ref<Texture> getSphereMap() { return sphere; }
    void setSphereMap(const Ref<Texture>& t) { sphere = t; }
    Ref<Texture> getSphereTexture() { return sphere; }
    void setSphereTexture(const Ref<Texture>& t) { sphere = t; }
};

struct Graphics3D : Object {
    static constexpr jint COMMAND_LIST_VERSION_1_0 = -33554432, COMMAND_END = -2147483647 - 1, COMMAND_NOP = -2130706432,
        COMMAND_FLUSH = -2113929216, COMMAND_ATTRIBUTE = -2097152000, COMMAND_CLIP = -2080374784,
        COMMAND_CENTER = -2063597568, COMMAND_TEXTURE = -2046820352, COMMAND_AFFINE_INDEX = -2030043136,
        COMMAND_PARALLEL_SCALE = -1879048192, COMMAND_PARALLEL_SIZE = -1862270976,
        COMMAND_PERSPECTIVE_FOV = -1845493760, COMMAND_PERSPECTIVE_WH = -1828716544,
        COMMAND_AMBIENT_LIGHT = -1610612736, COMMAND_DIRECTION_LIGHT = -1593835520, COMMAND_THRESHOLD = -1358954496,
        PRIMITVE_POINTS = 16777216, PRIMITVE_LINES = 33554432, PRIMITVE_TRIANGLES = 50331648,
        PRIMITVE_QUADS = 67108864, PRIMITVE_POINT_SPRITES = 83886080,
        ENV_ATTR_LIGHTING = 1, ENV_ATTR_SPHERE_MAP = 2, ENV_ATTR_TOON_SHADING = 4, ENV_ATTR_SEMI_TRANSPARENT = 8,
        PATTR_LIGHTING = 1, PATTR_SPHERE_MAP = 2, PATTR_COLORKEY = 16, PATTR_BLEND_NORMAL = 0, PATTR_BLEND_HALF = 32,
        PATTR_BLEND_ADD = 64, PATTR_BLEND_SUB = 96, PDATA_NORMAL_NONE = 0, PDATA_NORMAL_PER_FACE = 512,
        PDATA_NORMAL_PER_VERTEX = 768, PDATA_COLOR_NONE = 0, PDATA_COLOR_PER_COMMAND = 1024,
        PDATA_COLOR_PER_FACE = 2048, PDATA_TEXURE_COORD_NONE = 0, PDATA_TEXURE_COORD = 12288;
    Ref<Graphics> target;
    struct Pending;                         // the draws bind() collects until flush() (micro3d.cpp)
    std::shared_ptr<Pending> pending;
    Graphics3D() = default;
    void bind(const Ref<Graphics>& g);
    void release(const Ref<Graphics>& g);
    void flush();
    void dispose() { target = nullptr; pending.reset(); }
    void renderFigure(const Ref<Figure>& figure, jint x, jint y, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect);
    void drawFigure(const Ref<Figure>& figure, jint x, jint y, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect) {
        renderFigure(figure, x, y, layout, effect);
        flush();
    }
    void renderPrimitives(const Ref<Texture>& texture, jint x, jint y, const Ref<FigureLayout>& layout, const Ref<Effect3D>& effect,
                          jint command, jint numPrimitives, const Arr<jint>& vertexCoords, const Arr<jint>& normals,
                          const Arr<jint>& textureCoords, const Arr<jint>& colors);
    void drawCommandList(const Arr<Ref<Texture>>& textures, jint x, jint y, const Ref<FigureLayout>& layout,
                         const Ref<Effect3D>& effect, const Arr<jint>& commandlist);
    void drawCommandList(const Ref<Texture>& texture, jint x, jint y, const Ref<FigureLayout>& layout,
                         const Ref<Effect3D>& effect, const Arr<jint>& commandlist);
};

} // namespace micro3d
using namespace micro3d;
} // namespace j2me
