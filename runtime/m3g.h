// M3G (JSR-184, javax.microedition.m3g) for the translated games: the object model, its argument
// checks and the .m3g loader (m3g.cpp, the same as the oracle's Java adapter in
// oracle/adapter/javax/microedition/m3g, so everything a game reads back agrees), and a software
// renderer (m3g_render.cpp, native only). animate() applies nothing and returns 0 on both sides.
//
// The types live in j2me::m3g (Mascot Capsule also has a Graphics3D and a Light) and are visible in
// j2me for the generated code, which includes this header when a game imports the package.
#pragma once
#include "midp.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace j2me {
namespace m3g {

struct AnimationTrack;

struct Object3D : Object {
    jint userID = 0;
    std::vector<Ref<AnimationTrack>> tracks;
    Ref<Object> userObject;
    virtual jint animate(jint) { return 0; }
    // The objects this one refers to, in the oracle's order (Object3D.references).
    virtual void references(std::vector<Object3D*>& out);
    Ref<Object3D> find(jint id);
    jint getReferences(const Arr<Ref<Object3D>>& refs);
    jint getUserID() { return userID; }
    void setUserID(jint id) { userID = id; }
    Ref<Object> getUserObject() { return userObject; }
    void setUserObject(const Ref<Object>& o) { userObject = o; }
    void addAnimationTrack(const Ref<AnimationTrack>& t);
    Ref<AnimationTrack> getAnimationTrack(jint index);
    void removeAnimationTrack(const Ref<AnimationTrack>& t);
    jint getAnimationTrackCount() { return static_cast<jint>(tracks.size()); }
};

struct Transform : Object {
    float m[16];
    Transform() { setIdentity(); }
    explicit Transform(const Ref<Transform>& t) { set(t); }
    void setIdentity();
    void set(const Ref<Transform>& t);
    void set(const Arr<jfloat>& matrix);
    void get(const Arr<jfloat>& matrix);
    void invert();
    void transpose();
    void postMultiply(const Ref<Transform>& t);
    void postScale(jfloat sx, jfloat sy, jfloat sz);
    void postTranslate(jfloat tx, jfloat ty, jfloat tz);
    void postRotate(jfloat angle, jfloat ax, jfloat ay, jfloat az);
    void postRotateQuat(jfloat qx, jfloat qy, jfloat qz, jfloat qw);
    void transform(const Arr<jfloat>& v);
};

struct Transformable : Object3D {
    float tx = 0, ty = 0, tz = 0, angle = 0, ax = 0, ay = 0, az = 1, sx = 1, sy = 1, sz = 1;
    Ref<Transform> matrix = jnew<Transform>();
    void setOrientation(jfloat a, jfloat x, jfloat y, jfloat z);
    void preRotate(jfloat a, jfloat x, jfloat y, jfloat z) { setOrientation(a, x, y, z); }
    void postRotate(jfloat a, jfloat x, jfloat y, jfloat z) { setOrientation(a, x, y, z); }
    void getOrientation(const Arr<jfloat>& out);
    void setScale(jfloat x, jfloat y, jfloat z) { sx = x; sy = y; sz = z; }
    void scale(jfloat x, jfloat y, jfloat z) { sx *= x; sy *= y; sz *= z; }
    void getScale(const Arr<jfloat>& out);
    void setTranslation(jfloat x, jfloat y, jfloat z) { tx = x; ty = y; tz = z; }
    void translate(jfloat x, jfloat y, jfloat z) { tx += x; ty += y; tz += z; }
    void getTranslation(const Arr<jfloat>& out);
    void setTransform(const Ref<Transform>& t);
    void getTransform(const Ref<Transform>& t);
    void getCompositeTransform(const Ref<Transform>& t);
    void composite(float* out) const;   // T R S M
};

struct Camera;
struct Node : Transformable {
    static constexpr jint NONE = 144, ORIGIN = 145, X_AXIS = 146, Y_AXIS = 147, Z_AXIS = 148;
    Node* parent = nullptr;
    bool rendering = true, picking = true;
    float alpha = 1;
    jint scope = -1;
    Ref<Node> getParent() { return Ref<Node>(parent); }
    jboolean getTransformTo(const Ref<Node>& target, const Ref<Transform>& t);
    void setAlignment(const Ref<Node>&, jint, const Ref<Node>&, jint) {}
    void align(const Ref<Node>&) {}
    void setAlphaFactor(jfloat a);
    jfloat getAlphaFactor() { return alpha; }
    void setRenderingEnable(jboolean e) { rendering = e; }
    jboolean isRenderingEnabled() { return rendering; }
    void setPickingEnable(jboolean e) { picking = e; }
    jboolean isPickingEnabled() { return picking; }
    void setScope(jint s) { scope = s; }
    jint getScope() { return scope; }
};

struct RayIntersection : Object {
    Ref<Node> getIntersected() { return nullptr; }
    jfloat getDistance() { return 0; }
};

struct Group : Node {
    std::vector<Ref<Node>> children;
    void references(std::vector<Object3D*>& out) override;
    void addChild(const Ref<Node>& child);
    void removeChild(const Ref<Node>& child);
    jint getChildCount() { return static_cast<jint>(children.size()); }
    Ref<Node> getChild(jint index);
    jboolean pick(jint, jfloat, jfloat, jfloat, jfloat, jfloat, jfloat, const Ref<RayIntersection>&) { return false; }
    jboolean pick(jint, jfloat, jfloat, const Ref<Camera>&, const Ref<RayIntersection>&) { return false; }
};

struct Background;
struct World : Group {
    Ref<Camera> camera;
    Ref<Background> background;
    void references(std::vector<Object3D*>& out) override;
    void setBackground(const Ref<Background>& b) { background = b; }
    Ref<Background> getBackground() { return background; }
    void setActiveCamera(const Ref<Camera>& c);
    Ref<Camera> getActiveCamera() { return camera; }
};

struct Camera : Node {
    static constexpr jint GENERIC = 48, PARALLEL = 49, PERSPECTIVE = 50;
    jint projection = GENERIC;
    float fovy = 0, aspect = 0, nearZ = 0, farZ = 0;
    Ref<Transform> generic = jnew<Transform>();
    void setParallel(jfloat h, jfloat a, jfloat n, jfloat f);
    void setPerspective(jfloat fy, jfloat a, jfloat n, jfloat f);
    void setGeneric(const Ref<Transform>& t);
    jint getProjection(const Ref<Transform>& t);
    jint getProjection(const Arr<jfloat>& p);
};

struct Light : Node {
    static constexpr jint AMBIENT = 128, DIRECTIONAL = 129, OMNI = 130, SPOT = 131;
    jint mode = DIRECTIONAL, color = 0xFFFFFF;
    float intensity = 1, spotAngle = 45, spotExponent = 0, c = 1, l = 0, q = 0;
    void setMode(jint m);
    jint getMode() { return mode; }
    void setIntensity(jfloat i) { intensity = i; }
    jfloat getIntensity() { return intensity; }
    void setColor(jint rgb) { color = rgb & 0xFFFFFF; }
    jint getColor() { return color; }
    void setSpotAngle(jfloat a);
    void setSpotExponent(jfloat e);
    void setAttenuation(jfloat c0, jfloat l0, jfloat q0);
};

struct Image2D : Object3D {
    static constexpr jint ALPHA = 96, LUMINANCE = 97, LUMINANCE_ALPHA = 98, RGB = 99, RGBA = 100;
    jint format = RGB, width = 0, height = 0;
    bool mutableImage = false;
    std::vector<std::uint32_t> pixels;  // 0xAARRGGBB, top row first (drawing only)
    Image2D() = default;
    Image2D(jint f, const Ref<Object>& image);
    Image2D(jint f, jint w, jint h);
    Image2D(jint f, jint w, jint h, const Arr<jbyte>& data);
    Image2D(jint f, jint w, jint h, const Arr<jbyte>& data, const Arr<jbyte>& palette);
    void set(jint x, jint y, jint w, jint h, const Arr<jbyte>& data);
    jboolean isMutable() { return mutableImage; }
    jint getFormat() { return format; }
    jint getWidth() { return width; }
    jint getHeight() { return height; }
};

struct Texture2D : Transformable {
    static constexpr jint FILTER_BASE_LEVEL = 208, FILTER_LINEAR = 209, FILTER_NEAREST = 210, FUNC_ADD = 224,
        FUNC_BLEND = 225, FUNC_DECAL = 226, FUNC_MODULATE = 227, FUNC_REPLACE = 228, WRAP_CLAMP = 240, WRAP_REPEAT = 241;
    static constexpr jint MAX = 256;
    Ref<Image2D> image;
    jint blending = FUNC_MODULATE, wrapS = WRAP_REPEAT, wrapT = WRAP_REPEAT, levelFilter = FILTER_BASE_LEVEL,
         imageFilter = FILTER_NEAREST, blendColor = 0;
    Texture2D() = default;
    explicit Texture2D(const Ref<Image2D>& i) { setImage(i); }
    void references(std::vector<Object3D*>& out) override;
    void setImage(const Ref<Image2D>& i);
    Ref<Image2D> getImage() { return image; }
    void setFiltering(jint level, jint img);
    jint getLevelFilter() { return levelFilter; }
    jint getImageFilter() { return imageFilter; }
    void setWrapping(jint s, jint t);
    jint getWrappingS() { return wrapS; }
    jint getWrappingT() { return wrapT; }
    void setBlending(jint f);
    jint getBlending() { return blending; }
    void setBlendColor(jint rgb) { blendColor = rgb & 0xFFFFFF; }
    jint getBlendColor() { return blendColor; }
};

struct Material : Object3D {
    static constexpr jint AMBIENT = 1024, DIFFUSE = 2048, EMISSIVE = 4096, SPECULAR = 8192;
    jint ambient = 0x00333333, diffuse = static_cast<jint>(0xFFCCCCCCu), emissive = 0, specular = 0;
    float shininess = 0;
    bool tracking = false;
    void setColor(jint target, jint argb);
    jint getColor(jint target);
    void setShininess(jfloat s);
    jfloat getShininess() { return shininess; }
    void setVertexColorTrackingEnable(jboolean e) { tracking = e; }
    jboolean isVertexColorTrackingEnabled() { return tracking; }
};

struct CompositingMode : Object3D {
    static constexpr jint ALPHA = 64, ALPHA_ADD = 65, MODULATE = 66, MODULATE_X2 = 67, REPLACE = 68;
    jint blending = REPLACE;
    float threshold = 0, offsetFactor = 0, offsetUnits = 0;
    bool depthTest = true, depthWrite = true, colorWrite = true, alphaWrite = true;
    void setBlending(jint m);
    jint getBlending() { return blending; }
    void setAlphaThreshold(jfloat t);
    jfloat getAlphaThreshold() { return threshold; }
    void setDepthOffset(jfloat f, jfloat u) { offsetFactor = f; offsetUnits = u; }
    void setDepthTestEnable(jboolean e) { depthTest = e; }
    jboolean isDepthTestEnabled() { return depthTest; }
    void setDepthWriteEnable(jboolean e) { depthWrite = e; }
    jboolean isDepthWriteEnabled() { return depthWrite; }
    void setColorWriteEnable(jboolean e) { colorWrite = e; }
    void setAlphaWriteEnable(jboolean e) { alphaWrite = e; }
};

struct PolygonMode : Object3D {
    static constexpr jint CULL_BACK = 160, CULL_FRONT = 161, CULL_NONE = 162, SHADE_FLAT = 164, SHADE_SMOOTH = 165,
        WINDING_CCW = 168, WINDING_CW = 169;
    jint culling = CULL_BACK, shading = SHADE_SMOOTH, winding = WINDING_CCW;
    bool twoSided = false, localCamera = false, perspective = true;
    void setCulling(jint m);
    jint getCulling() { return culling; }
    void setWinding(jint m);
    jint getWinding() { return winding; }
    void setShading(jint m);
    jint getShading() { return shading; }
    void setTwoSidedLightingEnable(jboolean e) { twoSided = e; }
    void setLocalCameraLightingEnable(jboolean e) { localCamera = e; }
    void setPerspectiveCorrectionEnable(jboolean e) { perspective = e; }
};

struct Fog : Object3D {
    static constexpr jint EXPONENTIAL = 80, LINEAR = 81;
    jint mode = LINEAR, color = 0;
    float density = 1, nearZ = 0, farZ = 1;
    void setMode(jint m);
    void setLinear(jfloat n, jfloat f) { nearZ = n; farZ = f; }
    void setDensity(jfloat d);
    void setColor(jint rgb) { color = rgb & 0xFFFFFF; }
    jint getColor() { return color; }
};

struct Background : Object3D {
    static constexpr jint BORDER = 32, REPEAT = 33;
    jint color = 0, modeX = BORDER, modeY = BORDER, cx = 0, cy = 0, cw = 0, ch = 0;
    Ref<Image2D> image;
    bool colorClear = true, depthClear = true;
    void references(std::vector<Object3D*>& out) override;
    void setColorClearEnable(jboolean e) { colorClear = e; }
    jboolean isColorClearEnabled() { return colorClear; }
    void setDepthClearEnable(jboolean e) { depthClear = e; }
    jboolean isDepthClearEnabled() { return depthClear; }
    void setColor(jint argb) { color = argb; }
    jint getColor() { return color; }
    void setImage(const Ref<Image2D>& i);
    Ref<Image2D> getImage() { return image; }
    void setImageMode(jint x, jint y);
    void setCrop(jint x, jint y, jint w, jint h);
};

struct Appearance : Object3D {
    static constexpr jint TEXTURE_UNITS = 2;
    jint layer = 0;
    Ref<CompositingMode> compositing;
    Ref<Fog> fog;
    Ref<PolygonMode> polygon;
    Ref<Material> material;
    Ref<Texture2D> textures[TEXTURE_UNITS];
    void references(std::vector<Object3D*>& out) override;
    void setLayer(jint l);
    jint getLayer() { return layer; }
    void setFog(const Ref<Fog>& f) { fog = f; }
    Ref<Fog> getFog() { return fog; }
    void setPolygonMode(const Ref<PolygonMode>& p) { polygon = p; }
    Ref<PolygonMode> getPolygonMode() { return polygon; }
    void setCompositingMode(const Ref<CompositingMode>& c) { compositing = c; }
    Ref<CompositingMode> getCompositingMode() { return compositing; }
    void setTexture(jint index, const Ref<Texture2D>& t);
    Ref<Texture2D> getTexture(jint index);
    void setMaterial(const Ref<Material>& m) { material = m; }
    Ref<Material> getMaterial() { return material; }
};

struct VertexArray : Object3D {
    jint count = 0, components = 0, size = 0;
    std::vector<std::int16_t> values;  // count * components (drawing only)
    VertexArray() = default;
    VertexArray(jint n, jint c, jint s);
    void set(jint first, jint n, const Arr<jshort>& v);
    void set(jint first, jint n, const Arr<jbyte>& v);
    void get(jint first, jint n, const Arr<jshort>& v);
    void get(jint first, jint n, const Arr<jbyte>& v);
    jint getVertexCount() { return count; }
    jint getComponentCount() { return components; }
    jint getComponentType() { return size; }
    void check(jint first, jint n, jint length, jint s);
};

struct VertexBuffer : Object3D {
    Ref<VertexArray> positions, normals, colors;
    Ref<VertexArray> texCoords[Appearance::TEXTURE_UNITS];
    float posScale = 1, posBias[3] = {0, 0, 0};
    float texScale[Appearance::TEXTURE_UNITS] = {1, 1}, texBias[Appearance::TEXTURE_UNITS][3] = {};
    jint defaultColor = -1;
    void references(std::vector<Object3D*>& out) override;
    jint count(const VertexArray* except);
    void sameCount(const Ref<VertexArray>& a, const VertexArray* replaced);
    jint getVertexCount() { return count(nullptr); }
    void setPositions(const Ref<VertexArray>& a, jfloat scale, const Arr<jfloat>& bias);
    void setTexCoords(jint index, const Ref<VertexArray>& a, jfloat scale, const Arr<jfloat>& bias);
    void setNormals(const Ref<VertexArray>& a);
    void setColors(const Ref<VertexArray>& a);
    Ref<VertexArray> getPositions(const Arr<jfloat>&) { return positions; }
    Ref<VertexArray> getTexCoords(jint index, const Arr<jfloat>& sb);
    Ref<VertexArray> getNormals() { return normals; }
    Ref<VertexArray> getColors() { return colors; }
    void setDefaultColor(jint argb) { defaultColor = argb; }
    jint getDefaultColor() { return defaultColor; }
};

struct IndexBuffer : Object3D {
    jint indexCount = 0;
    std::vector<std::uint32_t> triangles;  // three indices per triangle, strips expanded (drawing only)
    jint getIndexCount() { return indexCount; }
    void getIndices(const Arr<jint>& out);
};

struct TriangleStripArray : IndexBuffer {
    TriangleStripArray() = default;
    TriangleStripArray(jint first, const Arr<jint>& lengths);
    TriangleStripArray(const Arr<jint>& indices, const Arr<jint>& lengths);
    void build(const std::vector<std::uint32_t>& indices, const std::vector<jint>& lengths);
};

struct Mesh : Node {
    Ref<VertexBuffer> vertices;
    std::vector<Ref<IndexBuffer>> submeshes;
    std::vector<Ref<Appearance>> appearances;
    Mesh() = default;
    Mesh(const Ref<VertexBuffer>& v, const Ref<IndexBuffer>& s, const Ref<Appearance>& a);
    Mesh(const Ref<VertexBuffer>& v, const Arr<Ref<IndexBuffer>>& s, const Arr<Ref<Appearance>>& a);
    void references(std::vector<Object3D*>& out) override;
    void setAppearance(jint index, const Ref<Appearance>& a);
    Ref<Appearance> getAppearance(jint index);
    Ref<IndexBuffer> getIndexBuffer(jint index);
    Ref<VertexBuffer> getVertexBuffer() { return vertices; }
    jint getSubmeshCount() { return static_cast<jint>(submeshes.size()); }
};

struct MorphingMesh : Mesh {
    std::vector<Ref<VertexBuffer>> targets;
    std::vector<float> weights;
    void references(std::vector<Object3D*>& out) override;
    jint getMorphTargetCount() { return static_cast<jint>(targets.size()); }
};

struct SkinnedMesh : Mesh {
    Ref<Group> skeleton;
    void references(std::vector<Object3D*>& out) override;
    Ref<Group> getSkeleton() { return skeleton; }
};

struct Sprite3D : Node {
    Ref<Image2D> image;
    Ref<Appearance> appearance;
    bool scaled = false;
    jint cx = 0, cy = 0, cw = 0, ch = 0;
    Sprite3D() = default;
    Sprite3D(jboolean s, const Ref<Image2D>& i, const Ref<Appearance>& a);
    void references(std::vector<Object3D*>& out) override;
    void setImage(const Ref<Image2D>& i);
    Ref<Image2D> getImage() { return image; }
    void setAppearance(const Ref<Appearance>& a) { appearance = a; }
    Ref<Appearance> getAppearance() { return appearance; }
    void setCrop(jint x, jint y, jint w, jint h) { cx = x; cy = y; cw = w; ch = h; }
    jboolean isScaled() { return scaled; }
};

struct KeyframeSequence : Object3D {
    static constexpr jint CONSTANT = 192, LINEAR = 176, LOOP = 193, SLERP = 177, SPLINE = 178, SQUAD = 179, STEP = 180;
    jint keyframes = 0, components = 0, interpolation = LINEAR, duration = 0, repeat = CONSTANT, first = 0, last = 0;
    KeyframeSequence() = default;
    KeyframeSequence(jint n, jint c, jint i);
    void setKeyframe(jint index, jint time, const Arr<jfloat>& value);
    void setValidRange(jint f, jint l);
    void setDuration(jint d);
    jint getDuration() { return duration; }
    void setRepeatMode(jint m);
    jint getRepeatMode() { return repeat; }
    jint getKeyframeCount() { return keyframes; }
    jint getComponentCount() { return components; }
    jint getInterpolationType() { return interpolation; }
};

struct AnimationController : Object3D {
    float speed = 1, weight = 1, refSequence = 0;
    jint start = 0, end = 0, refWorld = 0;
    void setActiveInterval(jint s, jint e);
    void setPosition(jfloat sequenceTime, jint worldTime) { refSequence = sequenceTime; refWorld = worldTime; }
    jfloat getPosition(jint worldTime) { return refSequence + speed * static_cast<float>(worldTime - refWorld); }
    void setSpeed(jfloat s, jint worldTime) { refSequence = getPosition(worldTime); refWorld = worldTime; speed = s; }
    jfloat getSpeed() { return speed; }
    void setWeight(jfloat w);
    jfloat getWeight() { return weight; }
};

struct AnimationTrack : Object3D {
    static constexpr jint ALPHA = 256, AMBIENT_COLOR = 257, COLOR = 258, CROP = 259, DENSITY = 260, DIFFUSE_COLOR = 261,
        EMISSIVE_COLOR = 262, FAR_DISTANCE = 263, FIELD_OF_VIEW = 264, INTENSITY = 265, MORPH_WEIGHTS = 266,
        NEAR_DISTANCE = 267, ORIENTATION = 268, PICKABILITY = 269, SCALE = 270, SHININESS = 271, SPECULAR_COLOR = 272,
        SPOT_ANGLE = 273, SPOT_EXPONENT = 274, TRANSLATION = 275, VISIBILITY = 276;
    Ref<KeyframeSequence> sequence;
    Ref<AnimationController> controller;
    jint property = 0;
    AnimationTrack() = default;
    AnimationTrack(const Ref<KeyframeSequence>& s, jint p);
    void references(std::vector<Object3D*>& out) override;
    void setController(const Ref<AnimationController>& c) { controller = c; }
    Ref<AnimationController> getController() { return controller; }
    Ref<KeyframeSequence> getKeyframeSequence() { return sequence; }
    jint getTargetProperty() { return property; }
};

struct Loader {
    static Arr<Ref<Object3D>> load(const Ref<String>& name);
    static Arr<Ref<Object3D>> load(const Arr<jbyte>& data, jint offset);
};

struct RenderState;  // m3g_render.cpp
struct Graphics3D : Object {
    static constexpr jint ANTIALIAS = 2, DITHER = 4, TRUE_COLOR = 8, OVERWRITE = 16;
    Ref<Object> target;
    Ref<Camera> camera;
    Ref<Transform> cameraTransform;
    std::vector<std::pair<Ref<Light>, Ref<Transform>>> lights;
    std::shared_ptr<RenderState> state;
    jint viewX = 0, viewY = 0, viewW = 0, viewH = 0;
    bool viewportSet = false, depthBuffer = true;
    float depthNear = 0, depthFar = 1;
    static Ref<Graphics3D> getInstance();
    void bindTarget(const Ref<Object>& t) { bindTarget(t, true, 0); }
    void bindTarget(const Ref<Object>& t, jboolean depthBuffer, jint hints);
    void releaseTarget();
    Ref<Object> getTarget() { return target; }
    void setViewport(jint x, jint y, jint w, jint h);
    void setDepthRange(jfloat n, jfloat f);
    void clear(const Ref<Background>& b);
    void render(const Ref<World>& w);
    void render(const Ref<Node>& n, const Ref<Transform>& t);
    void render(const Ref<VertexBuffer>& v, const Ref<IndexBuffer>& i, const Ref<Appearance>& a, const Ref<Transform>& t) {
        render(v, i, a, t, -1);
    }
    void render(const Ref<VertexBuffer>& v, const Ref<IndexBuffer>& i, const Ref<Appearance>& a, const Ref<Transform>& t, jint scope);
    void setCamera(const Ref<Camera>& c, const Ref<Transform>& t);
    jint addLight(const Ref<Light>& l, const Ref<Transform>& t);
    void resetLights() { lights.clear(); }
};

// m3g_render.cpp: the drawing behind Graphics3D (argument checks are in m3g.cpp).
void renderBegin(Graphics3D& g);
void renderClear(Graphics3D& g, const Background* b);
void renderNode(Graphics3D& g, Node& n, const float* world);
void renderImmediate(Graphics3D& g, VertexBuffer& v, IndexBuffer& i, Appearance& a, const float* world);
void renderEnd(Graphics3D& g);

} // namespace m3g
using namespace m3g;
} // namespace j2me
