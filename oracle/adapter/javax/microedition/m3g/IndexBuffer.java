package javax.microedition.m3g;

public abstract class IndexBuffer extends Object3D {
    int indexCount;
    IndexBuffer() {}
    public int getIndexCount() { return indexCount; }
    public void getIndices(int[] indices) {
        if (indices == null) throw new NullPointerException();
        if (indices.length < indexCount) throw new IllegalArgumentException();
    }
}
