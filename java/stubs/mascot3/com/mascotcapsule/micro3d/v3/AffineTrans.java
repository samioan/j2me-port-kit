package com.mascotcapsule.micro3d.v3;

/** Compile-time stub (j2pk reference): API signatures only, no behaviour. */
public class AffineTrans {
    public int m00, m01, m02, m03, m10, m11, m12, m13, m20, m21, m22, m23;
    public AffineTrans() {}
    public AffineTrans(int[] a) {}
    public AffineTrans(int[] a, int offset) {}
    public AffineTrans(int[][] a) {}
    public AffineTrans(AffineTrans a) {}
    public AffineTrans(int m00, int m01, int m02, int m03, int m10, int m11, int m12, int m13, int m20, int m21, int m22, int m23) {}
    public final void set(AffineTrans a) {}
    public final void set(int[] a) {}
    public final void set(int[] a, int offset) {}
    public final void set(int[][] a) {}
    public final void set(int m00, int m01, int m02, int m03, int m10, int m11, int m12, int m13, int m20, int m21, int m22, int m23) {}
    public final void get(int[] a) {}
    public final void get(int[] a, int offset) {}
    public final void setElement(int row, int column, int value) {}
    public final int getElement(int row, int column) { return 0; }
    public final void setIdentity() {}
    public final void setRotation(Vector3D v, int r) {}
    public final void rotationX(int r) {}
    public final void rotationY(int r) {}
    public final void rotationZ(int r) {}
    public final void rotationV(Vector3D v, int r) {}
    public final void setViewTrans(Vector3D position, Vector3D look, Vector3D up) {}
    public final void lookAt(Vector3D position, Vector3D look, Vector3D up) {}
    public final void multiply(AffineTrans a) {}
    public final void multiply(AffineTrans a1, AffineTrans a2) {}
    public final void mul(AffineTrans a) {}
    public final void mul(AffineTrans a1, AffineTrans a2) {}
    public final Vector3D transform(Vector3D v) { return null; }
    public final void transPoint(int[] src, int srcOffset, int[] dst, int dstOffset, int count) {}
}
