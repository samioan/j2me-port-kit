package javax.microedition.m3g;

/** Translation, orientation (angle, axis), scale and a general matrix; composite = T R S M. */
public abstract class Transformable extends Object3D {
    float tx, ty, tz, angle, ax, ay, az = 1, sx = 1, sy = 1, sz = 1;
    final Transform matrix = new Transform();
    Transformable() {}
    public void setOrientation(float a, float x, float y, float z) {
        if (a != 0 && x == 0 && y == 0 && z == 0) throw new IllegalArgumentException();
        angle = a; ax = x; ay = y; az = z;
    }
    public void preRotate(float a, float x, float y, float z) { setOrientation(a, x, y, z); }
    public void postRotate(float a, float x, float y, float z) { setOrientation(a, x, y, z); }
    public void getOrientation(float[] out) {
        if (out == null) throw new NullPointerException();
        if (out.length < 4) throw new IllegalArgumentException();
        out[0] = angle; out[1] = ax; out[2] = ay; out[3] = az;
    }
    public void setScale(float x, float y, float z) { sx = x; sy = y; sz = z; }
    public void scale(float x, float y, float z) { sx *= x; sy *= y; sz *= z; }
    public void getScale(float[] out) {
        if (out == null) throw new NullPointerException();
        if (out.length < 3) throw new IllegalArgumentException();
        out[0] = sx; out[1] = sy; out[2] = sz;
    }
    public void setTranslation(float x, float y, float z) { tx = x; ty = y; tz = z; }
    public void translate(float x, float y, float z) { tx += x; ty += y; tz += z; }
    public void getTranslation(float[] out) {
        if (out == null) throw new NullPointerException();
        if (out.length < 3) throw new IllegalArgumentException();
        out[0] = tx; out[1] = ty; out[2] = tz;
    }
    public void setTransform(Transform t) {
        if (t == null) matrix.setIdentity();
        else matrix.set(t);
    }
    public void getTransform(Transform t) {
        if (t == null) throw new NullPointerException();
        t.set(matrix);
    }
    public void getCompositeTransform(Transform t) {
        if (t == null) throw new NullPointerException();
        t.setIdentity();
        t.postTranslate(tx, ty, tz);
        t.postRotate(angle, ax, ay, az);
        t.postScale(sx, sy, sz);
        t.postMultiply(matrix);
    }
}
