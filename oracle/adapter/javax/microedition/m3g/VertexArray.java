package javax.microedition.m3g;

/** VertexArray: the values exist natively only; the checks are the same. */
public class VertexArray extends Object3D {
    int count, components, size;
    VertexArray() {}
    public VertexArray(int n, int c, int s) {
        if (n < 1 || n > 65535 || c < 2 || c > 4 || s < 1 || s > 2) throw new IllegalArgumentException();
        count = n; components = c; size = s;
    }
    private void check(int first, int n, int length, int s) {
        if (size != s) throw new IllegalStateException();
        if (n < 0 || first < 0 || first + n > count) throw new IndexOutOfBoundsException();
        if (length < n * components) throw new IllegalArgumentException();
    }
    public void set(int first, int n, short[] v) {
        if (v == null) throw new NullPointerException();
        check(first, n, v.length, 2);
    }
    public void set(int first, int n, byte[] v) {
        if (v == null) throw new NullPointerException();
        check(first, n, v.length, 1);
    }
    public void get(int first, int n, short[] v) {
        if (v == null) throw new NullPointerException();
        check(first, n, v.length, 2);
    }
    public void get(int first, int n, byte[] v) {
        if (v == null) throw new NullPointerException();
        check(first, n, v.length, 1);
    }
    public int getVertexCount() { return count; }
    public int getComponentCount() { return components; }
    public int getComponentType() { return size; }
}
