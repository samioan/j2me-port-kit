package javax.microedition.m3g;

public class Camera extends Node {
    public static final int GENERIC = 48, PARALLEL = 49, PERSPECTIVE = 50;
    int projection = GENERIC;
    float fovy, aspect, near, far;
    final Transform generic = new Transform();
    public Camera() {}
    public void setParallel(float h, float a, float n, float f) {
        if (h <= 0 || a <= 0) throw new IllegalArgumentException();
        projection = PARALLEL; fovy = h; aspect = a; near = n; far = f;
    }
    public void setPerspective(float fy, float a, float n, float f) {
        if (fy <= 0 || fy >= 180 || a <= 0 || n <= 0 || f <= 0) throw new IllegalArgumentException();
        projection = PERSPECTIVE; fovy = fy; aspect = a; near = n; far = f;
    }
    public void setGeneric(Transform t) {
        if (t == null) throw new NullPointerException();
        projection = GENERIC;
        generic.set(t);
    }
    public int getProjection(Transform t) {
        if (t != null) t.set(generic);
        return projection;
    }
    public int getProjection(float[] p) {
        if (p != null) {
            if (p.length < 4) throw new IllegalArgumentException();
            p[0] = fovy; p[1] = aspect; p[2] = near; p[3] = far;
        }
        return projection;
    }
}
