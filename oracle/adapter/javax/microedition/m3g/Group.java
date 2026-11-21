package javax.microedition.m3g;

public class Group extends Node {
    final java.util.Vector children = new java.util.Vector();
    public Group() {}
    void references(java.util.Vector out) {
        super.references(out);
        for (int i = 0; i < children.size(); i++) out.addElement(children.elementAt(i));
    }
    public void addChild(Node child) {
        if (child == null) throw new NullPointerException();
        if (child == this || child instanceof World || child.parent != null) throw new IllegalArgumentException();
        for (Node n = this; n != null; n = n.parent) if (n == child) throw new IllegalArgumentException();
        child.parent = this;
        children.addElement(child);
    }
    public void removeChild(Node child) {
        if (child != null && children.removeElement(child)) child.parent = null;
    }
    public int getChildCount() { return children.size(); }
    public Node getChild(int index) {
        if (index < 0 || index >= children.size()) throw new IndexOutOfBoundsException();
        return (Node) children.elementAt(index);
    }
    public boolean pick(int scope, float x, float y, float z, float dx, float dy, float dz, RayIntersection ri) { return false; }
    public boolean pick(int scope, float x, float y, Camera camera, RayIntersection ri) { return false; }
}
