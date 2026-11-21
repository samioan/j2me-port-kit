package javax.microedition.m3g;

/**
 * Oracle-only Loader: the .m3g file format (JSR-184 chapter 6), as kit/runtime/m3g.cpp reads it. The
 * objects are built with what a game can read back; vertex data and pixels are skipped. load returns
 * the objects no other object refers to, in file order (not the header). Malformed data: IOException.
 */
public class Loader {
    private static final byte[] IDENT = {(byte) 0xAB, 0x4A, 0x53, 0x52, 0x31, 0x38, 0x34, (byte) 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};
    private Loader() {}

    public static Object3D[] load(String name) throws java.io.IOException {
        if (name == null) throw new NullPointerException();
        java.io.InputStream in = oracle.OracleSyst.resource(Loader.class, name.startsWith("/") ? name : "/" + name);
        if (in == null) throw new java.io.IOException("missing resource " + name);
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        byte[] buf = new byte[4096];
        for (int k; (k = in.read(buf)) > 0;) out.write(buf, 0, k);
        return load(out.toByteArray(), 0);
    }

    public static Object3D[] load(byte[] data, int offset) throws java.io.IOException {
        if (data == null) throw new NullPointerException();
        if (offset < 0 || offset >= data.length) throw new IndexOutOfBoundsException();
        try {
            return parse(data, offset);
        } catch (RuntimeException e) {
            throw new java.io.IOException("invalid M3G data");
        }
    }

    static final class In {
        final byte[] b;
        int p;
        final int end;
        In(byte[] b, int p, int end) { this.b = b; this.p = p; this.end = end; }
        void need(int n) { if (n < 0 || p + n > end) throw new IllegalArgumentException("truncated"); }
        int u8() { need(1); return b[p++] & 0xff; }
        boolean bool() { int v = u8(); if (v > 1) throw new IllegalArgumentException("boolean"); return v == 1; }
        int u16() { need(2); int v = (b[p] & 0xff) | (b[p + 1] & 0xff) << 8; p += 2; return v; }
        int i32() { need(4); int v = (b[p] & 0xff) | (b[p + 1] & 0xff) << 8 | (b[p + 2] & 0xff) << 16 | (b[p + 3] & 0xff) << 24; p += 4; return v; }
        float f32() { return Float.intBitsToFloat(i32()); }
        void skip(int n) { need(n); p += n; }
        int rgb() { return u8() << 16 | u8() << 8 | u8(); }
        int rgba() { int r = rgb(); return u8() << 24 | r; }
        int count(int unit) { int n = i32(); if (n < 0 || (long) n * unit > end - p) throw new IllegalArgumentException("count"); return n; }
    }

    private static Object3D[] parse(byte[] data, int offset) throws java.io.IOException {
        for (int i = 0; i < IDENT.length; i++)
            if (offset + i >= data.length || data[offset + i] != IDENT[i]) throw new java.io.IOException("not an M3G file");
        java.util.Vector objects = new java.util.Vector();
        objects.addElement(null);  // index 0: null; the header is object 1
        int p = offset + IDENT.length;
        while (p < data.length) {
            In s = new In(data, p, data.length);
            int compression = s.u8();
            int total = s.i32(), uncompressed = s.i32();
            if (total < 13 || p + total > data.length) throw new java.io.IOException("section length");
            byte[] body;
            int bodyStart;
            if (compression == 0) {
                body = data;
                bodyStart = p + 9;
                if (uncompressed != total - 13) throw new java.io.IOException("section length");
            } else if (compression == 1) {
                java.util.zip.Inflater inf = new java.util.zip.Inflater();
                inf.setInput(data, p + 9, total - 13);
                body = new byte[uncompressed];
                try {
                    if (inf.inflate(body) != uncompressed) throw new java.io.IOException("section data");
                } catch (java.util.zip.DataFormatException e) {
                    throw new java.io.IOException("section data");
                }
                bodyStart = 0;
            } else {
                throw new java.io.IOException("compression");
            }
            In o = new In(body, bodyStart, bodyStart + uncompressed);
            while (o.p < o.end) {
                int type = o.u8();
                int length = o.i32();
                o.need(length);
                In f = new In(body, o.p, o.p + length);
                objects.addElement(object(type, f, objects));
                if (f.p != f.end) throw new java.io.IOException("object length");
                o.p += length;
            }
            p += total;
        }
        java.util.Vector refs = new java.util.Vector();
        for (int i = 1; i < objects.size(); i++) {
            Object o = objects.elementAt(i);
            if (o instanceof Object3D) ((Object3D) o).references(refs);
        }
        java.util.Vector roots = new java.util.Vector();
        for (int i = 1; i < objects.size(); i++) {
            Object o = objects.elementAt(i);
            if (o instanceof Object3D && !refs.contains(o)) roots.addElement(o);
        }
        Object3D[] out = new Object3D[roots.size()];
        roots.copyInto(out);
        return out;
    }

    private static Object ref(In f, java.util.Vector objects, Class type) {
        int i = f.i32();
        if (i == 0) return null;
        if (i < 0 || i >= objects.size()) throw new IllegalArgumentException("reference");
        Object o = objects.elementAt(i);
        if (o == null || !type.isInstance(o)) throw new IllegalArgumentException("reference type");
        return o;
    }

    private static void object3d(Object3D o, In f, java.util.Vector objects) {
        o.userID = f.i32();
        int n = f.count(4);
        for (int i = 0; i < n; i++) {
            AnimationTrack t = (AnimationTrack) ref(f, objects, AnimationTrack.class);
            if (t == null) throw new IllegalArgumentException("track");
            o.tracks.addElement(t);
        }
        n = f.count(8);
        for (int i = 0; i < n; i++) {
            f.i32();
            f.skip(f.count(1));
        }
    }

    private static void transformable(Transformable o, In f, java.util.Vector objects) {
        object3d(o, f, objects);
        if (f.bool()) {
            o.tx = f.f32(); o.ty = f.f32(); o.tz = f.f32();
            o.sx = f.f32(); o.sy = f.f32(); o.sz = f.f32();
            o.angle = f.f32(); o.ax = f.f32(); o.ay = f.f32(); o.az = f.f32();
        }
        if (f.bool()) {
            float[] m = new float[16];
            for (int i = 0; i < 16; i++) m[i] = f.f32();
            o.matrix.set(m);
        }
    }

    private static void node(Node o, In f, java.util.Vector objects) {
        transformable(o, f, objects);
        o.rendering = f.bool();
        o.picking = f.bool();
        o.alpha = f.u8() / 255.0f;
        o.scope = f.i32();
        if (f.bool()) {
            f.u8(); f.u8();
            ref(f, objects, Node.class);
            ref(f, objects, Node.class);
        }
    }

    private static void group(Group o, In f, java.util.Vector objects) {
        node(o, f, objects);
        int n = f.count(4);
        for (int i = 0; i < n; i++) {
            Node c = (Node) ref(f, objects, Node.class);
            if (c == null || c.parent != null || c == o) throw new IllegalArgumentException("child");
            c.parent = o;
            o.children.addElement(c);
        }
    }

    private static void mesh(Mesh o, In f, java.util.Vector objects) {
        node(o, f, objects);
        o.vertices = (VertexBuffer) ref(f, objects, VertexBuffer.class);
        int n = f.count(8);
        if (o.vertices == null || n == 0) throw new IllegalArgumentException("mesh");
        o.submeshes = new IndexBuffer[n];
        o.appearances = new Appearance[n];
        for (int i = 0; i < n; i++) {
            o.submeshes[i] = (IndexBuffer) ref(f, objects, IndexBuffer.class);
            if (o.submeshes[i] == null) throw new IllegalArgumentException("submesh");
            o.appearances[i] = (Appearance) ref(f, objects, Appearance.class);
        }
    }

    private static Object object(int type, In f, java.util.Vector objects) throws java.io.IOException {
        switch (type) {
            case 0: {  // header
                int major = f.u8(), minor = f.u8();
                if (major != 1 || minor != 0) throw new java.io.IOException("version");
                f.bool(); f.i32(); f.i32();
                while (f.u8() != 0) {}
                return "header";
            }
            case 1: {
                AnimationController o = new AnimationController();
                object3d(o, f, objects);
                o.speed = f.f32(); o.weight = f.f32(); o.start = f.i32(); o.end = f.i32(); o.refSequence = f.f32(); o.refWorld = f.i32();
                return o;
            }
            case 2: {
                AnimationTrack o = new AnimationTrack();
                object3d(o, f, objects);
                o.sequence = (KeyframeSequence) ref(f, objects, KeyframeSequence.class);
                o.controller = (AnimationController) ref(f, objects, AnimationController.class);
                o.property = f.i32();
                if (o.sequence == null) throw new IllegalArgumentException("track");
                return o;
            }
            case 3: {
                Appearance o = new Appearance();
                object3d(o, f, objects);
                o.layer = (byte) f.u8();
                o.compositing = (CompositingMode) ref(f, objects, CompositingMode.class);
                o.fog = (Fog) ref(f, objects, Fog.class);
                o.polygon = (PolygonMode) ref(f, objects, PolygonMode.class);
                o.material = (Material) ref(f, objects, Material.class);
                int n = f.count(4);
                for (int i = 0; i < n; i++) {
                    Texture2D t = (Texture2D) ref(f, objects, Texture2D.class);
                    if (i < Appearance.TEXTURE_UNITS) o.textures[i] = t;
                }
                return o;
            }
            case 4: {
                Background o = new Background();
                object3d(o, f, objects);
                o.color = f.rgba();
                o.image = (Image2D) ref(f, objects, Image2D.class);
                o.modeX = f.u8(); o.modeY = f.u8();
                o.cx = f.i32(); o.cy = f.i32(); o.cw = f.i32(); o.ch = f.i32();
                o.depthClear = f.bool(); o.colorClear = f.bool();
                return o;
            }
            case 5: {
                Camera o = new Camera();
                node(o, f, objects);
                o.projection = f.u8();
                if (o.projection == Camera.GENERIC) {
                    float[] m = new float[16];
                    for (int i = 0; i < 16; i++) m[i] = f.f32();
                    o.generic.set(m);
                } else {
                    o.fovy = f.f32(); o.aspect = f.f32(); o.near = f.f32(); o.far = f.f32();
                }
                return o;
            }
            case 6: {
                CompositingMode o = new CompositingMode();
                object3d(o, f, objects);
                o.depthTest = f.bool(); o.depthWrite = f.bool(); o.colorWrite = f.bool(); o.alphaWrite = f.bool();
                o.blending = f.u8(); o.threshold = f.u8() / 255.0f; o.offsetFactor = f.f32(); o.offsetUnits = f.f32();
                return o;
            }
            case 7: {
                Fog o = new Fog();
                object3d(o, f, objects);
                o.color = f.rgb();
                o.mode = f.u8();
                if (o.mode == Fog.EXPONENTIAL) o.density = f.f32();
                else { o.near = f.f32(); o.far = f.f32(); }
                return o;
            }
            case 8: {
                PolygonMode o = new PolygonMode();
                object3d(o, f, objects);
                o.culling = f.u8(); o.shading = f.u8(); o.winding = f.u8();
                o.twoSided = f.bool(); o.localCamera = f.bool(); o.perspective = f.bool();
                return o;
            }
            case 9: { Group o = new Group(); group(o, f, objects); return o; }
            case 10: {
                Image2D o = new Image2D();
                object3d(o, f, objects);
                o.format = f.u8();
                o.mutable = f.bool();
                o.width = f.i32();
                o.height = f.i32();
                if (!o.mutable) {
                    f.skip(f.count(1));
                    f.skip(f.count(1));
                }
                return o;
            }
            case 11: {
                TriangleStripArray o = new TriangleStripArray();
                object3d(o, f, objects);
                int enc = f.u8();
                switch (enc) {
                    case 0: f.i32(); break;
                    case 1: f.u8(); break;
                    case 2: f.u16(); break;
                    case 128: f.skip(4 * f.count(4)); break;
                    case 129: f.skip(f.count(1)); break;
                    case 130: f.skip(2 * f.count(2)); break;
                    default: throw new IllegalArgumentException("index encoding");
                }
                int n = f.count(4), total = 0;
                for (int i = 0; i < n; i++) total += f.i32();
                o.indexCount = total;
                return o;
            }
            case 12: {
                Light o = new Light();
                node(o, f, objects);
                o.c = f.f32(); o.l = f.f32(); o.q = f.f32();
                o.color = f.rgb(); o.mode = f.u8(); o.intensity = f.f32(); o.spotAngle = f.f32(); o.spotExponent = f.f32();
                return o;
            }
            case 13: {
                Material o = new Material();
                object3d(o, f, objects);
                o.ambient = f.rgb(); o.diffuse = f.rgba(); o.emissive = f.rgb(); o.specular = f.rgb();
                o.shininess = f.f32(); o.tracking = f.bool();
                return o;
            }
            case 14: { Mesh o = new Mesh(); mesh(o, f, objects); return o; }
            case 15: {
                MorphingMesh o = new MorphingMesh();
                mesh(o, f, objects);
                int n = f.count(8);
                o.targets = new VertexBuffer[n];
                o.weights = new float[n];
                for (int i = 0; i < n; i++) { o.targets[i] = (VertexBuffer) ref(f, objects, VertexBuffer.class); o.weights[i] = f.f32(); }
                return o;
            }
            case 16: {
                SkinnedMesh o = new SkinnedMesh();
                mesh(o, f, objects);
                o.skeleton = (Group) ref(f, objects, Group.class);
                int n = f.count(16);
                for (int i = 0; i < n; i++) { ref(f, objects, Node.class); f.i32(); f.i32(); f.i32(); }
                return o;
            }
            case 17: {
                Texture2D o = new Texture2D();
                transformable(o, f, objects);
                o.image = (Image2D) ref(f, objects, Image2D.class);
                if (o.image == null) throw new IllegalArgumentException("texture image");
                o.blendColor = f.rgb(); o.blending = f.u8(); o.wrapS = f.u8(); o.wrapT = f.u8();
                o.levelFilter = f.u8(); o.imageFilter = f.u8();
                return o;
            }
            case 18: {
                Sprite3D o = new Sprite3D();
                node(o, f, objects);
                o.image = (Image2D) ref(f, objects, Image2D.class);
                o.appearance = (Appearance) ref(f, objects, Appearance.class);
                o.scaled = f.bool(); o.cx = f.i32(); o.cy = f.i32(); o.cw = f.i32(); o.ch = f.i32();
                return o;
            }
            case 19: {
                KeyframeSequence o = new KeyframeSequence();
                object3d(o, f, objects);
                o.interpolation = f.u8(); o.repeat = f.u8();
                int enc = f.u8();
                o.duration = f.i32(); o.first = f.i32(); o.last = f.i32();
                o.components = f.i32(); o.keyframes = f.i32();
                if (o.components < 0 || o.keyframes < 0) throw new IllegalArgumentException("keyframes");
                long size = enc == 0 ? (long) o.keyframes * (4 + 4L * o.components)
                          : enc == 1 ? 8L * o.components + (long) o.keyframes * (4 + o.components)
                          : enc == 2 ? 8L * o.components + (long) o.keyframes * (4 + 2L * o.components) : -1;
                if (size < 0 || size > f.end - f.p) throw new IllegalArgumentException("keyframe data");
                f.skip((int) size);
                return o;
            }
            case 20: {
                VertexArray o = new VertexArray();
                object3d(o, f, objects);
                o.size = f.u8(); o.components = f.u8();
                f.u8();
                o.count = f.u16();
                if (o.size < 1 || o.size > 2) throw new IllegalArgumentException("vertex size");
                f.skip(o.size * o.components * o.count);
                return o;
            }
            case 21: {
                VertexBuffer o = new VertexBuffer();
                object3d(o, f, objects);
                o.defaultColor = f.rgba();
                o.positions = (VertexArray) ref(f, objects, VertexArray.class);
                f.skip(16);
                o.normals = (VertexArray) ref(f, objects, VertexArray.class);
                o.colors = (VertexArray) ref(f, objects, VertexArray.class);
                int n = f.count(20);
                for (int i = 0; i < n; i++) {
                    VertexArray t = (VertexArray) ref(f, objects, VertexArray.class);
                    if (i < o.texCoords.length) o.texCoords[i] = t;
                    f.skip(16);
                }
                return o;
            }
            case 22: {
                World o = new World();
                group(o, f, objects);
                o.camera = (Camera) ref(f, objects, Camera.class);
                o.background = (Background) ref(f, objects, Background.class);
                return o;
            }
            case 255:
                throw new java.io.IOException("external references are not supported");
            default:
                throw new java.io.IOException("unknown object type " + type);
        }
    }
}
