package javax.microedition.m3g;

public class Mesh extends Node {
    VertexBuffer vertices;
    IndexBuffer[] submeshes;
    Appearance[] appearances;
    Mesh() {}
    public Mesh(VertexBuffer v, IndexBuffer s, Appearance a) {
        if (v == null || s == null) throw new NullPointerException();
        vertices = v; submeshes = new IndexBuffer[]{s}; appearances = new Appearance[]{a};
    }
    public Mesh(VertexBuffer v, IndexBuffer[] s, Appearance[] a) {
        if (v == null || s == null) throw new NullPointerException();
        if (s.length == 0 || (a != null && a.length < s.length)) throw new IllegalArgumentException();
        for (int i = 0; i < s.length; i++) if (s[i] == null) throw new NullPointerException();
        vertices = v; submeshes = (IndexBuffer[]) s.clone(); appearances = new Appearance[s.length];
        if (a != null) System.arraycopy(a, 0, appearances, 0, s.length);
    }
    void references(java.util.Vector out) {
        super.references(out);
        out.addElement(vertices);
        for (int i = 0; i < submeshes.length; i++) {
            out.addElement(submeshes[i]);
            if (appearances[i] != null) out.addElement(appearances[i]);
        }
    }
    public void setAppearance(int index, Appearance a) {
        if (index < 0 || index >= appearances.length) throw new IndexOutOfBoundsException();
        appearances[index] = a;
    }
    public Appearance getAppearance(int index) {
        if (index < 0 || index >= appearances.length) throw new IndexOutOfBoundsException();
        return appearances[index];
    }
    public IndexBuffer getIndexBuffer(int index) {
        if (index < 0 || index >= submeshes.length) throw new IndexOutOfBoundsException();
        return submeshes[index];
    }
    public VertexBuffer getVertexBuffer() { return vertices; }
    public int getSubmeshCount() { return submeshes.length; }
}
