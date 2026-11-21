package javax.microedition.m3g;

/** Compile-time stub (j2pk reference): API signatures only, no behaviour. */
public abstract class Node extends Transformable {
    public static final int NONE = 144, ORIGIN = 145, X_AXIS = 146, Y_AXIS = 147, Z_AXIS = 148;
    Node() {}
    public Node getParent() { return null; }
    public boolean getTransformTo(Node target, Transform transform) { return false; }
    public void setAlignment(Node zRef, int zTarget, Node yRef, int yTarget) {}
    public void setAlphaFactor(float alphaFactor) {}
    public float getAlphaFactor() { return 0; }
    public void setRenderingEnable(boolean enable) {}
    public boolean isRenderingEnabled() { return false; }
    public void setPickingEnable(boolean enable) {}
    public boolean isPickingEnabled() { return false; }
    public void setScope(int scope) {}
    public int getScope() { return 0; }
    public final void align(Node reference) {}
}
