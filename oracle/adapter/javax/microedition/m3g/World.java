package javax.microedition.m3g;

public class World extends Group {
    Camera camera;
    Background background;
    public World() {}
    void references(java.util.Vector out) {
        super.references(out);
        if (camera != null) out.addElement(camera);
        if (background != null) out.addElement(background);
    }
    public void setBackground(Background b) { background = b; }
    public Background getBackground() { return background; }
    public void setActiveCamera(Camera c) {
        if (c == null) throw new NullPointerException();
        camera = c;
    }
    public Camera getActiveCamera() { return camera; }
}
