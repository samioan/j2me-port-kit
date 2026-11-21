package javax.microedition.m3g;

/** Compile-time stub (j2pk reference): API signatures only, no behaviour. */
public class Group extends Node {
    public Group() {}
    public void addChild(Node child) {}
    public void removeChild(Node child) {}
    public int getChildCount() { return 0; }
    public Node getChild(int index) { return null; }
    public boolean pick(int scope, float x, float y, float z, float dx, float dy, float dz, RayIntersection ri) { return false; }
    public boolean pick(int scope, float x, float y, Camera camera, RayIntersection ri) { return false; }
}
