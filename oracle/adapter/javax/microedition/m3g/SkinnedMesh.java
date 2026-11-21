package javax.microedition.m3g;

public class SkinnedMesh extends Mesh {
    Group skeleton;
    SkinnedMesh() {}
    public SkinnedMesh(VertexBuffer v, IndexBuffer s, Appearance a, Group sk) {
        super(v, s, a);
        if (sk == null) throw new NullPointerException();
        skeleton = sk;
    }
    void references(java.util.Vector out) {
        super.references(out);
        if (skeleton != null) out.addElement(skeleton);
    }
    public Group getSkeleton() { return skeleton; }
}
