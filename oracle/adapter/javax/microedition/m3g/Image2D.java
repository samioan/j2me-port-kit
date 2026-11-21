package javax.microedition.m3g;

/** Image2D: format and size (the pixels exist natively only). From an lcdui Image or as loaded. */
public class Image2D extends Object3D {
    public static final int ALPHA = 96, LUMINANCE = 97, LUMINANCE_ALPHA = 98, RGB = 99, RGBA = 100;
    int format, width, height;
    boolean mutable;
    Image2D() {}
    static void checkFormat(int f) {
        if (f < ALPHA || f > RGBA) throw new IllegalArgumentException();
    }
    public Image2D(int f, Object image) {
        checkFormat(f);
        if (image == null) throw new NullPointerException();
        if (!(image instanceof javax.microedition.lcdui.Image)) throw new IllegalArgumentException();
        javax.microedition.lcdui.Image i = (javax.microedition.lcdui.Image) image;
        format = f; width = i.getWidth(); height = i.getHeight();
    }
    public Image2D(int f, int w, int h) {
        checkFormat(f);
        if (w <= 0 || h <= 0) throw new IllegalArgumentException();
        format = f; width = w; height = h; mutable = true;
    }
    public Image2D(int f, int w, int h, byte[] pixels) {
        checkFormat(f);
        if (pixels == null) throw new NullPointerException();
        if (w <= 0 || h <= 0 || pixels.length < w * h * bytes(f)) throw new IllegalArgumentException();
        format = f; width = w; height = h;
    }
    public Image2D(int f, int w, int h, byte[] pixels, byte[] palette) {
        checkFormat(f);
        if (pixels == null || palette == null) throw new NullPointerException();
        if (w <= 0 || h <= 0 || pixels.length < w * h) throw new IllegalArgumentException();
        format = f; width = w; height = h;
    }
    static int bytes(int f) { return f == RGBA ? 4 : f == RGB ? 3 : f == LUMINANCE_ALPHA ? 2 : 1; }
    public void set(int x, int y, int w, int h, byte[] image) {
        if (image == null) throw new NullPointerException();
        if (!mutable) throw new IllegalStateException();
        if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > width || y + h > height) throw new IllegalArgumentException();
    }
    public boolean isMutable() { return mutable; }
    public int getFormat() { return format; }
    public int getWidth() { return width; }
    public int getHeight() { return height; }
}
