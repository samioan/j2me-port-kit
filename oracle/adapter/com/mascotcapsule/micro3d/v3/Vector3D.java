package com.mascotcapsule.micro3d.v3;

/** Oracle-only Vector3D (kit/runtime/micro3d.cpp has the same arithmetic). */
public class Vector3D {
    public int x, y, z;
    public Vector3D() {}
    public Vector3D(Vector3D v) { x = v.x; y = v.y; z = v.z; }
    public Vector3D(int x, int y, int z) { this.x = x; this.y = y; this.z = z; }
    public final void set(Vector3D v) { x = v.x; y = v.y; z = v.z; }
    public final void set(int x, int y, int z) { this.x = x; this.y = y; this.z = z; }
    public final void setX(int x) { this.x = x; }
    public final void setY(int y) { this.y = y; }
    public final void setZ(int z) { this.z = z; }
    public final int getX() { return x; }
    public final int getY() { return y; }
    public final int getZ() { return z; }
    /** Scales to length 4096 (unchanged when zero). */
    public final void unit() {
        long len = Util3D.isqrt((long) x * x + (long) y * y + (long) z * z);
        if (len == 0) return;
        x = (int) (((long) x << 12) / len);
        y = (int) (((long) y << 12) / len);
        z = (int) (((long) z << 12) / len);
    }
    /** The plain integer dot product (no fixed-point shift; Devil May Cry 3D divides it itself). */
    public final int innerProduct(Vector3D v) { return x * v.x + y * v.y + z * v.z; }
    public static int innerProduct(Vector3D a, Vector3D b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    /** this = this x v, in fixed point (>> 12). */
    public final void outerProduct(Vector3D v) {
        int nx = (int) (((long) y * v.z - (long) z * v.y) >> 12);
        int ny = (int) (((long) z * v.x - (long) x * v.z) >> 12);
        int nz = (int) (((long) x * v.y - (long) y * v.x) >> 12);
        x = nx; y = ny; z = nz;
    }
    public static Vector3D outerProduct(Vector3D a, Vector3D b) {
        Vector3D r = new Vector3D(a);
        r.outerProduct(b);
        return r;
    }
}
