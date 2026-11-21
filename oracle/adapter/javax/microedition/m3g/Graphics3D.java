package javax.microedition.m3g;

/**
 * Oracle-only Graphics3D: nothing is drawn; the state checks are kit/runtime/m3g_render.cpp's. Rendering
 * without a camera draws nothing and releaseTarget without a target does nothing (no exception), on both
 * sides.
 */
public class Graphics3D {
    public static final int ANTIALIAS = 2, DITHER = 4, TRUE_COLOR = 8, OVERWRITE = 16;
    private static Graphics3D instance;
    private Object target;
    private Graphics3D() {}
    public static Graphics3D getInstance() {
        if (instance == null) instance = new Graphics3D();
        return instance;
    }
    public void bindTarget(Object t) { bindTarget(t, true, 0); }
    public void bindTarget(Object t, boolean depthBuffer, int hints) {
        if (t == null) throw new NullPointerException();
        if (!(t instanceof javax.microedition.lcdui.Graphics) && !(t instanceof Image2D)) throw new IllegalArgumentException();
        if (target != null) throw new IllegalStateException("already bound");
        target = t;
    }
    public void releaseTarget() { target = null; }
    public Object getTarget() { return target; }
    public void setViewport(int x, int y, int w, int h) {
        if (w <= 0 || h <= 0) throw new IllegalArgumentException();
    }
    public void setDepthRange(float near, float far) {
        if (near < 0 || near > 1 || far < 0 || far > 1) throw new IllegalArgumentException();
    }
    public void clear(Background b) {
        if (target == null) throw new IllegalStateException("not bound");
    }
    public void render(World w) {
        if (w == null) throw new NullPointerException();
        if (target == null) throw new IllegalStateException("not bound");
    }
    public void render(Node n, Transform t) {
        if (n == null) throw new NullPointerException();
        if (target == null) throw new IllegalStateException("not bound");
    }
    public void render(VertexBuffer v, IndexBuffer i, Appearance a, Transform t) { render(v, i, a, t, -1); }
    public void render(VertexBuffer v, IndexBuffer i, Appearance a, Transform t, int scope) {
        if (v == null || i == null || a == null) throw new NullPointerException();
        if (target == null) throw new IllegalStateException("not bound");
    }
    public void setCamera(Camera c, Transform t) {}
    public int addLight(Light l, Transform t) {
        if (l == null) throw new NullPointerException();
        return 0;
    }
    public void resetLights() {}
    public static java.util.Hashtable getProperties() {
        java.util.Hashtable h = new java.util.Hashtable();
        h.put("supportAntialiasing", Boolean.FALSE);
        h.put("supportTrueColor", Boolean.TRUE);
        h.put("supportDithering", Boolean.FALSE);
        h.put("supportMipmapping", Boolean.FALSE);
        h.put("supportPerspectiveCorrection", Boolean.TRUE);
        h.put("supportLocalCameraLighting", Boolean.FALSE);
        h.put("maxLights", new Integer(8));
        h.put("maxViewportWidth", new Integer(1024));
        h.put("maxViewportHeight", new Integer(1024));
        h.put("maxViewportDimension", new Integer(1024));
        h.put("maxTextureDimension", new Integer(Texture2D.MAX));
        h.put("maxSpriteCropDimension", new Integer(1024));
        h.put("numTextureUnits", new Integer(Appearance.TEXTURE_UNITS));
        h.put("maxTransformsPerVertex", new Integer(4));
        return h;
    }
}
