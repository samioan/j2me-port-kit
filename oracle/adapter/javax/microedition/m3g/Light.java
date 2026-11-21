package javax.microedition.m3g;

public class Light extends Node {
    public static final int AMBIENT = 128, DIRECTIONAL = 129, OMNI = 130, SPOT = 131;
    int mode = DIRECTIONAL, color = 0xFFFFFF;
    float intensity = 1, spotAngle = 45, spotExponent, c = 1, l, q;
    public Light() {}
    public void setMode(int m) {
        if (m < AMBIENT || m > SPOT) throw new IllegalArgumentException();
        mode = m;
    }
    public int getMode() { return mode; }
    public void setIntensity(float i) { intensity = i; }
    public float getIntensity() { return intensity; }
    public void setColor(int rgb) { color = rgb & 0xFFFFFF; }
    public int getColor() { return color; }
    public void setSpotAngle(float a) {
        if (a < 0 || a > 90) throw new IllegalArgumentException();
        spotAngle = a;
    }
    public void setSpotExponent(float e) {
        if (e < 0 || e > 128) throw new IllegalArgumentException();
        spotExponent = e;
    }
    public void setAttenuation(float c0, float l0, float q0) {
        if (c0 < 0 || l0 < 0 || q0 < 0 || (c0 == 0 && l0 == 0 && q0 == 0)) throw new IllegalArgumentException();
        c = c0; l = l0; q = q0;
    }
}
