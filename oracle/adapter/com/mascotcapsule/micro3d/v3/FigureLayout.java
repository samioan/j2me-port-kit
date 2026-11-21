package com.mascotcapsule.micro3d.v3;

/** Oracle-only FigureLayout: the values the renderer would use. */
public class FigureLayout {
    AffineTrans[] trans;
    int selected, scaleX = 512, scaleY = 512, centerX, centerY, near, far, angle, width, height, projection;
    public FigureLayout() {}
    public FigureLayout(AffineTrans trans, int sx, int sy, int cx, int cy) { setAffineTrans(trans); setScale(sx, sy); setCenter(cx, cy); }
    public final AffineTrans getAffineTrans() { return trans == null ? null : trans[selected]; }
    public final void setAffineTrans(AffineTrans t) { trans = t == null ? null : new AffineTrans[]{t}; selected = 0; }
    public final void setAffineTrans(AffineTrans[] t) { setAffineTransArray(t); }
    public final void setAffineTransArray(AffineTrans[] t) {
        if (t == null) throw new NullPointerException();
        trans = t;
        selected = 0;
    }
    public final void selectAffineTrans(int index) {
        if (trans == null || index < 0 || index >= trans.length) throw new IllegalArgumentException();
        selected = index;
    }
    public final int getScaleX() { return scaleX; }
    public final int getScaleY() { return scaleY; }
    public final void setScale(int sx, int sy) { scaleX = sx; scaleY = sy; projection = 0; }
    public final int getParallelWidth() { return width; }
    public final int getParallelHeight() { return height; }
    public final void setParallelSize(int w, int h) { width = w; height = h; projection = 1; }
    public final int getCenterX() { return centerX; }
    public final int getCenterY() { return centerY; }
    public final void setCenter(int cx, int cy) { centerX = cx; centerY = cy; }
    public final void setPerspective(int zNear, int zFar, int angle) { near = zNear; far = zFar; this.angle = angle; projection = 2; }
    public final void setPerspective(int zNear, int zFar, int w, int h) { near = zNear; far = zFar; width = w; height = h; projection = 3; }
}
