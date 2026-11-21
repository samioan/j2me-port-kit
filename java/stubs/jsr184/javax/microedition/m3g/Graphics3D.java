package javax.microedition.m3g;

/** Compile-time stub (j2pk reference): API signatures only, no behaviour. */
public class Graphics3D {
    public static final int ANTIALIAS = 2, DITHER = 4, TRUE_COLOR = 8, OVERWRITE = 16;
    private Graphics3D() {}
    public static Graphics3D getInstance() { return null; }
    public void bindTarget(Object target) {}
    public void bindTarget(Object target, boolean depthBuffer, int hints) {}
    public void releaseTarget() {}
    public void setViewport(int x, int y, int width, int height) {}
    public void setDepthRange(float near, float far) {}
    public void clear(Background background) {}
    public void render(World world) {}
    public void render(Node node, Transform transform) {}
    public void render(VertexBuffer vertices, IndexBuffer triangles, Appearance appearance, Transform transform) {}
    public void render(VertexBuffer vertices, IndexBuffer triangles, Appearance appearance, Transform transform, int scope) {}
    public void setCamera(Camera camera, Transform transform) {}
    public int addLight(Light light, Transform transform) { return 0; }
    public void resetLights() {}
    public static java.util.Hashtable getProperties() { return null; }
}
