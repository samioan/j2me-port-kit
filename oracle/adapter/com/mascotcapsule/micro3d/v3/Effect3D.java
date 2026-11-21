package com.mascotcapsule.micro3d.v3;

/** Oracle-only Effect3D. */
public class Effect3D {
    public static final int NORMAL_SHADING = 0, TOON_SHADING = 1;
    Light light;
    int shading, toonThreshold, toonHigh, toonLow;
    boolean transparency = true;
    Texture sphere;
    public Effect3D() {}
    public Effect3D(Light light, int shading, boolean isEnableTrans, Texture tex) {
        this.light = light; setShading(shading); transparency = isEnableTrans; sphere = tex;
    }
    public final Light getLight() { return light; }
    public final void setLight(Light light) { this.light = light; }
    public final int getShading() { return shading; }
    public final int getShadingType() { return shading; }
    public final void setShading(int s) {
        if (s != NORMAL_SHADING && s != TOON_SHADING) throw new IllegalArgumentException();
        shading = s;
    }
    public final void setShadingType(int s) { setShading(s); }
    public final int getToonThreshold() { return toonThreshold; }
    public final int getToonHigh() { return toonHigh; }
    public final int getToonLow() { return toonLow; }
    public final void setToonParams(int threshold, int high, int low) { toonThreshold = threshold; toonHigh = high; toonLow = low; }
    public final boolean isSemiTransparentEnabled() { return transparency; }
    public final void setSemiTransparentEnabled(boolean e) { transparency = e; }
    public final boolean isTransparency() { return transparency; }
    public final void setTransparency(boolean e) { transparency = e; }
    public final Texture getSphereMap() { return sphere; }
    public final void setSphereMap(Texture t) { sphere = t; }
    public final Texture getSphereTexture() { return sphere; }
    public final void setSphereTexture(Texture t) { sphere = t; }
}
