package com.mascotcapsule.micro3d.v3;

/**
 * Oracle-only AffineTrans: a 3x4 fixed-point matrix (4096 = 1.0), the same arithmetic as
 * kit/runtime/micro3d.cpp. rotationX/Y/Z/V set the whole matrix (translation 0). setViewTrans takes
 * the camera position, the look direction and the up vector: view x right, y down, z forward.
 */
public class AffineTrans {
    public int m00, m01, m02, m03, m10, m11, m12, m13, m20, m21, m22, m23;
    public AffineTrans() {}
    public AffineTrans(int[] a) { set(a); }
    public AffineTrans(int[] a, int offset) { set(a, offset); }
    public AffineTrans(int[][] a) { set(a); }
    public AffineTrans(AffineTrans a) { set(a); }
    public AffineTrans(int m00, int m01, int m02, int m03, int m10, int m11, int m12, int m13, int m20, int m21, int m22, int m23) {
        set(m00, m01, m02, m03, m10, m11, m12, m13, m20, m21, m22, m23);
    }
    public final void set(AffineTrans a) { set(a.m00, a.m01, a.m02, a.m03, a.m10, a.m11, a.m12, a.m13, a.m20, a.m21, a.m22, a.m23); }
    public final void set(int[] a) { set(a, 0); }
    public final void set(int[] a, int o) { set(a[o], a[o + 1], a[o + 2], a[o + 3], a[o + 4], a[o + 5], a[o + 6], a[o + 7], a[o + 8], a[o + 9], a[o + 10], a[o + 11]); }
    public final void set(int[][] a) { set(a[0][0], a[0][1], a[0][2], a[0][3], a[1][0], a[1][1], a[1][2], a[1][3], a[2][0], a[2][1], a[2][2], a[2][3]); }
    public final void set(int m00, int m01, int m02, int m03, int m10, int m11, int m12, int m13, int m20, int m21, int m22, int m23) {
        this.m00 = m00; this.m01 = m01; this.m02 = m02; this.m03 = m03;
        this.m10 = m10; this.m11 = m11; this.m12 = m12; this.m13 = m13;
        this.m20 = m20; this.m21 = m21; this.m22 = m22; this.m23 = m23;
    }
    public final void get(int[] a) { get(a, 0); }
    public final void get(int[] a, int o) {
        a[o] = m00; a[o + 1] = m01; a[o + 2] = m02; a[o + 3] = m03; a[o + 4] = m10; a[o + 5] = m11;
        a[o + 6] = m12; a[o + 7] = m13; a[o + 8] = m20; a[o + 9] = m21; a[o + 10] = m22; a[o + 11] = m23;
    }
    public final void setElement(int row, int column, int value) {
        if (row < 0 || row > 2 || column < 0 || column > 3) throw new IllegalArgumentException();
        switch (row * 4 + column) {
            case 0: m00 = value; break; case 1: m01 = value; break; case 2: m02 = value; break; case 3: m03 = value; break;
            case 4: m10 = value; break; case 5: m11 = value; break; case 6: m12 = value; break; case 7: m13 = value; break;
            case 8: m20 = value; break; case 9: m21 = value; break; case 10: m22 = value; break; default: m23 = value; break;
        }
    }
    public final int getElement(int row, int column) {
        if (row < 0 || row > 2 || column < 0 || column > 3) throw new IllegalArgumentException();
        switch (row * 4 + column) {
            case 0: return m00; case 1: return m01; case 2: return m02; case 3: return m03;
            case 4: return m10; case 5: return m11; case 6: return m12; case 7: return m13;
            case 8: return m20; case 9: return m21; case 10: return m22; default: return m23;
        }
    }
    public final void setIdentity() { set(4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 4096, 0); }
    public final void rotationX(int r) { int s = Util3D.sin(r), c = Util3D.cos(r); set(4096, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0); }
    public final void rotationY(int r) { int s = Util3D.sin(r), c = Util3D.cos(r); set(c, 0, s, 0, 0, 4096, 0, 0, -s, 0, c, 0); }
    public final void rotationZ(int r) { int s = Util3D.sin(r), c = Util3D.cos(r); set(c, -s, 0, 0, s, c, 0, 0, 0, 0, 4096, 0); }
    /** Rotation by r about the unit (4096) axis v. */
    public final void rotationV(Vector3D v, int r) {
        long s = Util3D.sin(r), c = Util3D.cos(r), t = 4096 - c, x = v.x, y = v.y, z = v.z;
        set((int) (((x * x >> 12) * t >> 12) + c), (int) (((x * y >> 12) * t >> 12) - (z * s >> 12)), (int) (((x * z >> 12) * t >> 12) + (y * s >> 12)), 0,
            (int) (((x * y >> 12) * t >> 12) + (z * s >> 12)), (int) (((y * y >> 12) * t >> 12) + c), (int) (((y * z >> 12) * t >> 12) - (x * s >> 12)), 0,
            (int) (((x * z >> 12) * t >> 12) - (y * s >> 12)), (int) (((y * z >> 12) * t >> 12) + (x * s >> 12)), (int) (((z * z >> 12) * t >> 12) + c), 0);
    }
    public final void setRotation(Vector3D v, int r) { rotationV(v, r); }
    public final void setViewTrans(Vector3D position, Vector3D look, Vector3D up) {
        if (position == null || look == null || up == null) throw new NullPointerException();
        Vector3D z = new Vector3D(look);
        z.unit();
        Vector3D x = Vector3D.outerProduct(z, up);
        x.unit();
        Vector3D y = Vector3D.outerProduct(z, x);
        y.unit();
        set(x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0);
        m03 = (int) (-((long) x.x * position.x + (long) x.y * position.y + (long) x.z * position.z) >> 12);
        m13 = (int) (-((long) y.x * position.x + (long) y.y * position.y + (long) y.z * position.z) >> 12);
        m23 = (int) (-((long) z.x * position.x + (long) z.y * position.y + (long) z.z * position.z) >> 12);
    }
    public final void lookAt(Vector3D position, Vector3D look, Vector3D up) { setViewTrans(position, look, up); }
    /** this = a1 * a2 (a2 applied first). */
    public final void multiply(AffineTrans a1, AffineTrans a2) {
        long a00 = a1.m00, a01 = a1.m01, a02 = a1.m02, a03 = a1.m03, a10 = a1.m10, a11 = a1.m11, a12 = a1.m12, a13 = a1.m13,
             a20 = a1.m20, a21 = a1.m21, a22 = a1.m22, a23 = a1.m23;
        long b00 = a2.m00, b01 = a2.m01, b02 = a2.m02, b03 = a2.m03, b10 = a2.m10, b11 = a2.m11, b12 = a2.m12, b13 = a2.m13,
             b20 = a2.m20, b21 = a2.m21, b22 = a2.m22, b23 = a2.m23;
        set((int) ((a00 * b00 + a01 * b10 + a02 * b20) >> 12), (int) ((a00 * b01 + a01 * b11 + a02 * b21) >> 12),
            (int) ((a00 * b02 + a01 * b12 + a02 * b22) >> 12), (int) (((a00 * b03 + a01 * b13 + a02 * b23) >> 12) + a03),
            (int) ((a10 * b00 + a11 * b10 + a12 * b20) >> 12), (int) ((a10 * b01 + a11 * b11 + a12 * b21) >> 12),
            (int) ((a10 * b02 + a11 * b12 + a12 * b22) >> 12), (int) (((a10 * b03 + a11 * b13 + a12 * b23) >> 12) + a13),
            (int) ((a20 * b00 + a21 * b10 + a22 * b20) >> 12), (int) ((a20 * b01 + a21 * b11 + a22 * b21) >> 12),
            (int) ((a20 * b02 + a21 * b12 + a22 * b22) >> 12), (int) (((a20 * b03 + a21 * b13 + a22 * b23) >> 12) + a23));
    }
    public final void multiply(AffineTrans a) { multiply(this, a); }
    public final void mul(AffineTrans a) { multiply(this, a); }
    public final void mul(AffineTrans a1, AffineTrans a2) { multiply(a1, a2); }
    public final Vector3D transform(Vector3D v) {
        long x = v.x, y = v.y, z = v.z;
        return new Vector3D((int) (((m00 * x + m01 * y + m02 * z) >> 12) + m03), (int) (((m10 * x + m11 * y + m12 * z) >> 12) + m13),
                            (int) (((m20 * x + m21 * y + m22 * z) >> 12) + m23));
    }
    public final void transPoint(int[] src, int srcOffset, int[] dst, int dstOffset, int count) {
        for (int i = 0; i < count; i++) {
            Vector3D r = transform(new Vector3D(src[srcOffset + i * 3], src[srcOffset + i * 3 + 1], src[srcOffset + i * 3 + 2]));
            dst[dstOffset + i * 3] = r.x; dst[dstOffset + i * 3 + 1] = r.y; dst[dstOffset + i * 3 + 2] = r.z;
        }
    }
}
