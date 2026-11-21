package javax.microedition.m3g;

/** Compile-time stub (j2pk reference): API signatures only, no behaviour. */
public class Texture2D extends Transformable {
    public static final int FILTER_BASE_LEVEL = 208, FILTER_LINEAR = 209, FILTER_NEAREST = 210, FUNC_ADD = 224,
        FUNC_BLEND = 225, FUNC_DECAL = 226, FUNC_MODULATE = 227, FUNC_REPLACE = 228, WRAP_CLAMP = 240, WRAP_REPEAT = 241;
    public Texture2D(Image2D image) {}
    public void setImage(Image2D image) {}
    public Image2D getImage() { return null; }
    public void setFiltering(int levelFilter, int imageFilter) {}
    public void setWrapping(int wrapS, int wrapT) {}
    public void setBlending(int func) {}
    public void setBlendColor(int rgb) {}
}
