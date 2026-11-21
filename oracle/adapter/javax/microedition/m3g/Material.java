package javax.microedition.m3g;

/** getColor: DIFFUSE as 0xAARRGGBB, the others as 0x00RRGGBB (what a game compares, Galaxy on Fire's 0x00FF00). */
public class Material extends Object3D {
    public static final int AMBIENT = 1024, DIFFUSE = 2048, EMISSIVE = 4096, SPECULAR = 8192;
    int ambient = 0x00333333, diffuse = 0xFFCCCCCC, emissive, specular;
    float shininess;
    boolean tracking;
    public Material() {}
    public void setColor(int target, int argb) {
        if (target == 0 || (target & ~(AMBIENT | DIFFUSE | EMISSIVE | SPECULAR)) != 0) throw new IllegalArgumentException();
        if ((target & AMBIENT) != 0) ambient = argb & 0xFFFFFF;
        if ((target & DIFFUSE) != 0) diffuse = argb;
        if ((target & EMISSIVE) != 0) emissive = argb & 0xFFFFFF;
        if ((target & SPECULAR) != 0) specular = argb & 0xFFFFFF;
    }
    public int getColor(int target) {
        switch (target) {
            case AMBIENT: return ambient;
            case DIFFUSE: return diffuse;
            case EMISSIVE: return emissive;
            case SPECULAR: return specular;
            default: throw new IllegalArgumentException();
        }
    }
    public void setShininess(float s) {
        if (s < 0 || s > 128) throw new IllegalArgumentException();
        shininess = s;
    }
    public float getShininess() { return shininess; }
    public void setVertexColorTrackingEnable(boolean e) { tracking = e; }
    public boolean isVertexColorTrackingEnabled() { return tracking; }
}
