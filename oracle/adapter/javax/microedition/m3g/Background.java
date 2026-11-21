package javax.microedition.m3g;

public class Background extends Object3D {
    public static final int BORDER = 32, REPEAT = 33;
    int color, modeX = BORDER, modeY = BORDER, cx, cy, cw, ch;
    Image2D image;
    boolean colorClear = true, depthClear = true;
    public Background() {}
    void references(java.util.Vector out) {
        super.references(out);
        if (image != null) out.addElement(image);
    }
    public void setColorClearEnable(boolean e) { colorClear = e; }
    public boolean isColorClearEnabled() { return colorClear; }
    public void setDepthClearEnable(boolean e) { depthClear = e; }
    public boolean isDepthClearEnabled() { return depthClear; }
    public void setColor(int argb) { color = argb; }
    public int getColor() { return color; }
    public void setImage(Image2D i) {
        if (i != null && i.format != Image2D.RGB && i.format != Image2D.RGBA) throw new IllegalArgumentException();
        image = i;
        if (i != null) { cx = 0; cy = 0; cw = i.width; ch = i.height; }
    }
    public Image2D getImage() { return image; }
    public void setImageMode(int x, int y) {
        if ((x != BORDER && x != REPEAT) || (y != BORDER && y != REPEAT)) throw new IllegalArgumentException();
        modeX = x; modeY = y;
    }
    public void setCrop(int x, int y, int w, int h) {
        if (w < 0 || h < 0) throw new IllegalArgumentException();
        cx = x; cy = y; cw = w; ch = h;
    }
}
