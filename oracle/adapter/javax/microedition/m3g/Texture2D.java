package javax.microedition.m3g;

/** Texture2D: the image's sides must be powers of two up to MAX (Graphics3D maxTextureDimension). */
public class Texture2D extends Transformable {
    public static final int FILTER_BASE_LEVEL = 208, FILTER_LINEAR = 209, FILTER_NEAREST = 210, FUNC_ADD = 224,
        FUNC_BLEND = 225, FUNC_DECAL = 226, FUNC_MODULATE = 227, FUNC_REPLACE = 228, WRAP_CLAMP = 240, WRAP_REPEAT = 241;
    static final int MAX = 256;
    Image2D image;
    int blending = FUNC_MODULATE, wrapS = WRAP_REPEAT, wrapT = WRAP_REPEAT, levelFilter = FILTER_BASE_LEVEL,
        imageFilter = FILTER_NEAREST, blendColor;
    Texture2D() {}
    public Texture2D(Image2D i) { setImage(i); }
    void references(java.util.Vector out) {
        super.references(out);
        if (image != null) out.addElement(image);
    }
    static boolean pow2(int v) { return v > 0 && v <= MAX && (v & (v - 1)) == 0; }
    public void setImage(Image2D i) {
        if (i == null) throw new NullPointerException();
        if (!pow2(i.width) || !pow2(i.height)) throw new IllegalArgumentException();
        image = i;
    }
    public Image2D getImage() { return image; }
    public void setFiltering(int level, int img) {
        if ((level != FILTER_BASE_LEVEL && level != FILTER_LINEAR && level != FILTER_NEAREST)
            || (img != FILTER_LINEAR && img != FILTER_NEAREST)) throw new IllegalArgumentException();
        levelFilter = level; imageFilter = img;
    }
    public int getLevelFilter() { return levelFilter; }
    public int getImageFilter() { return imageFilter; }
    public void setWrapping(int s, int t) {
        if ((s != WRAP_CLAMP && s != WRAP_REPEAT) || (t != WRAP_CLAMP && t != WRAP_REPEAT)) throw new IllegalArgumentException();
        wrapS = s; wrapT = t;
    }
    public int getWrappingS() { return wrapS; }
    public int getWrappingT() { return wrapT; }
    public void setBlending(int f) {
        if (f < FUNC_ADD || f > FUNC_REPLACE) throw new IllegalArgumentException();
        blending = f;
    }
    public int getBlending() { return blending; }
    public void setBlendColor(int rgb) { blendColor = rgb & 0xFFFFFF; }
    public int getBlendColor() { return blendColor; }
}
