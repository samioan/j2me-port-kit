package javax.microedition.m3g;

/**
 * Oracle-only M3G (JSR-184). The object model, the argument checks and the .m3g loader are the same as
 * kit/runtime/m3g.cpp's, so everything a game can read back agrees with the native engine; nothing is
 * drawn. animate() applies no animation and returns 0 on both sides (no game here has keyframes).
 */
public abstract class Object3D {
    int userID;
    final java.util.Vector tracks = new java.util.Vector();
    Object userObject;
    Object3D() {}
    public int animate(int time) { return 0; }
    public Object3D duplicate() { throw new IllegalStateException("duplicate is not supported"); }
    public Object3D find(int id) {
        if (userID == id) return this;
        Object3D[] refs = new Object3D[getReferences(null)];
        getReferences(refs);
        for (int i = 0; i < refs.length; i++) {
            Object3D f = refs[i].find(id);
            if (f != null) return f;
        }
        return null;
    }
    /** The objects this one refers to, in a fixed order (m3g.cpp references()). */
    void references(java.util.Vector out) {
        for (int i = 0; i < tracks.size(); i++) out.addElement(tracks.elementAt(i));
    }
    public int getReferences(Object3D[] references) {
        java.util.Vector v = new java.util.Vector();
        references(v);
        if (references != null) {
            if (references.length < v.size()) throw new IllegalArgumentException();
            for (int i = 0; i < v.size(); i++) references[i] = (Object3D) v.elementAt(i);
        }
        return v.size();
    }
    public int getUserID() { return userID; }
    public void setUserID(int id) { userID = id; }
    public Object getUserObject() { return userObject; }
    public void setUserObject(Object o) { userObject = o; }
    public void addAnimationTrack(AnimationTrack t) {
        if (t == null) throw new NullPointerException();
        if (tracks.contains(t)) throw new IllegalArgumentException();
        tracks.addElement(t);
    }
    public AnimationTrack getAnimationTrack(int index) {
        if (index < 0 || index >= tracks.size()) throw new IndexOutOfBoundsException();
        return (AnimationTrack) tracks.elementAt(index);
    }
    public void removeAnimationTrack(AnimationTrack t) { tracks.removeElement(t); }
    public int getAnimationTrackCount() { return tracks.size(); }
}
