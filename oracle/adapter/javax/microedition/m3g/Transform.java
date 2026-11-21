package javax.microedition.m3g;

/** A 4x4 float matrix, row-major (m3g.cpp Transform). */
public class Transform {
    final float[] m = new float[16];
    public Transform() { setIdentity(); }
    public Transform(Transform t) { set(t); }
    public void setIdentity() {
        for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1 : 0;
    }
    public void set(Transform t) {
        if (t == null) throw new NullPointerException();
        System.arraycopy(t.m, 0, m, 0, 16);
    }
    public void set(float[] matrix) {
        if (matrix == null) throw new NullPointerException();
        if (matrix.length < 16) throw new IllegalArgumentException();
        System.arraycopy(matrix, 0, m, 0, 16);
    }
    public void get(float[] matrix) {
        if (matrix == null) throw new NullPointerException();
        if (matrix.length < 16) throw new IllegalArgumentException();
        System.arraycopy(m, 0, matrix, 0, 16);
    }
    public void invert() {
        float[] inv = new float[16];
        if (!M.invert(m, inv)) throw new ArithmeticException("singular matrix");
        System.arraycopy(inv, 0, m, 0, 16);
    }
    public void transpose() {
        for (int r = 0; r < 4; r++)
            for (int c = r + 1; c < 4; c++) { float t = m[r * 4 + c]; m[r * 4 + c] = m[c * 4 + r]; m[c * 4 + r] = t; }
    }
    public void postMultiply(Transform t) {
        if (t == null) throw new NullPointerException();
        M.mul(m, t.m, m);
    }
    public void postScale(float sx, float sy, float sz) {
        M.mul(m, new float[]{sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0, 0, 0, 1}, m);
    }
    public void postTranslate(float tx, float ty, float tz) {
        M.mul(m, new float[]{1, 0, 0, tx, 0, 1, 0, ty, 0, 0, 1, tz, 0, 0, 0, 1}, m);
    }
    public void postRotate(float angle, float ax, float ay, float az) {
        if (angle != 0 && ax == 0 && ay == 0 && az == 0) throw new IllegalArgumentException();
        M.mul(m, M.rotation(angle, ax, ay, az), m);
    }
    public void postRotateQuat(float qx, float qy, float qz, float qw) {
        if (qx == 0 && qy == 0 && qz == 0 && qw == 0) throw new IllegalArgumentException();
        M.mul(m, M.quat(qx, qy, qz, qw), m);
    }
    public void transform(float[] v) {
        if (v == null) throw new NullPointerException();
        if (v.length % 4 != 0) throw new IllegalArgumentException();
        for (int i = 0; i < v.length; i += 4) {
            float x = v[i], y = v[i + 1], z = v[i + 2], q = v[i + 3];
            for (int r = 0; r < 4; r++) v[i + r] = m[r * 4] * x + m[r * 4 + 1] * y + m[r * 4 + 2] * z + m[r * 4 + 3] * q;
        }
    }
    public void transform(VertexArray in, float[] out, boolean w) {
        if (in == null || out == null) throw new NullPointerException();
        throw new IllegalStateException("Transform.transform(VertexArray) is not supported");
    }
}
