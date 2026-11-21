package javax.microedition.m3g;

public class MorphingMesh extends Mesh {
    VertexBuffer[] targets = new VertexBuffer[0];
    float[] weights = new float[0];
    MorphingMesh() {}
    public MorphingMesh(VertexBuffer v, VertexBuffer[] t, IndexBuffer s, Appearance a) {
        super(v, s, a);
        if (t == null) throw new NullPointerException();
        targets = (VertexBuffer[]) t.clone();
        weights = new float[t.length];
    }
    void references(java.util.Vector out) {
        super.references(out);
        for (int i = 0; i < targets.length; i++) out.addElement(targets[i]);
    }
    public int getMorphTargetCount() { return targets.length; }
    public VertexBuffer getMorphTarget(int i) { return targets[i]; }
}
