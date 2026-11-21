package javax.microedition.m3g;

public class CompositingMode extends Object3D {
    public static final int ALPHA = 64, ALPHA_ADD = 65, MODULATE = 66, MODULATE_X2 = 67, REPLACE = 68;
    int blending = REPLACE;
    float threshold, offsetFactor, offsetUnits;
    boolean depthTest = true, depthWrite = true, colorWrite = true, alphaWrite = true;
    public CompositingMode() {}
    public void setBlending(int m) {
        if (m < ALPHA || m > REPLACE) throw new IllegalArgumentException();
        blending = m;
    }
    public int getBlending() { return blending; }
    public void setAlphaThreshold(float t) {
        if (t < 0 || t > 1) throw new IllegalArgumentException();
        threshold = t;
    }
    public float getAlphaThreshold() { return threshold; }
    public void setDepthOffset(float f, float u) { offsetFactor = f; offsetUnits = u; }
    public void setDepthTestEnable(boolean e) { depthTest = e; }
    public boolean isDepthTestEnabled() { return depthTest; }
    public void setDepthWriteEnable(boolean e) { depthWrite = e; }
    public boolean isDepthWriteEnabled() { return depthWrite; }
    public void setColorWriteEnable(boolean e) { colorWrite = e; }
    public void setAlphaWriteEnable(boolean e) { alphaWrite = e; }
}
