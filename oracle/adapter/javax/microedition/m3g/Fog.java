package javax.microedition.m3g;

public class Fog extends Object3D {
    public static final int EXPONENTIAL = 80, LINEAR = 81;
    int mode = LINEAR, color;
    float density = 1, near, far = 1;
    public Fog() {}
    public void setMode(int m) {
        if (m != EXPONENTIAL && m != LINEAR) throw new IllegalArgumentException();
        mode = m;
    }
    public void setLinear(float n, float f) { near = n; far = f; }
    public void setDensity(float d) {
        if (d < 0) throw new IllegalArgumentException();
        density = d;
    }
    public void setColor(int rgb) { color = rgb & 0xFFFFFF; }
    public int getColor() { return color; }
}
