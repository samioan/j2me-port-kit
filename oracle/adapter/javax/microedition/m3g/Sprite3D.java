package javax.microedition.m3g;

public class Sprite3D extends Node {
    Image2D image;
    Appearance appearance;
    boolean scaled;
    int cx, cy, cw, ch;
    Sprite3D() {}
    public Sprite3D(boolean s, Image2D i, Appearance a) {
        setImage(i);
        scaled = s; appearance = a;
    }
    void references(java.util.Vector out) {
        super.references(out);
        if (image != null) out.addElement(image);
        if (appearance != null) out.addElement(appearance);
    }
    public void setImage(Image2D i) {
        if (i == null) throw new NullPointerException();
        image = i; cx = 0; cy = 0; cw = i.width; ch = i.height;
    }
    public Image2D getImage() { return image; }
    public void setAppearance(Appearance a) { appearance = a; }
    public Appearance getAppearance() { return appearance; }
    public void setCrop(int x, int y, int w, int h) { cx = x; cy = y; cw = w; ch = h; }
    public boolean isScaled() { return scaled; }
}
