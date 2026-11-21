package javax.microedition.m3g;

public class TriangleStripArray extends IndexBuffer {
    TriangleStripArray() {}
    static int total(int[] lengths) {
        if (lengths == null) throw new NullPointerException();
        if (lengths.length == 0) throw new IllegalArgumentException();
        int n = 0;
        for (int i = 0; i < lengths.length; i++) {
            if (lengths[i] < 3) throw new IllegalArgumentException();
            n += lengths[i];
        }
        return n;
    }
    public TriangleStripArray(int first, int[] lengths) {
        int n = total(lengths);
        if (first < 0 || first + n > 65536) throw new IndexOutOfBoundsException();
        indexCount = n;
    }
    public TriangleStripArray(int[] indices, int[] lengths) {
        if (indices == null) throw new NullPointerException();
        int n = total(lengths);
        if (indices.length < n) throw new IllegalArgumentException();
        for (int i = 0; i < n; i++) if (indices[i] < 0 || indices[i] > 65535) throw new IllegalArgumentException();
        indexCount = n;
    }
}
