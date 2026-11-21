package javax.microedition.m3g;

public class AnimationTrack extends Object3D {
    public static final int ALPHA = 256, AMBIENT_COLOR = 257, COLOR = 258, CROP = 259, DENSITY = 260, DIFFUSE_COLOR = 261,
        EMISSIVE_COLOR = 262, FAR_DISTANCE = 263, FIELD_OF_VIEW = 264, INTENSITY = 265, MORPH_WEIGHTS = 266,
        NEAR_DISTANCE = 267, ORIENTATION = 268, PICKABILITY = 269, SCALE = 270, SHININESS = 271, SPECULAR_COLOR = 272,
        SPOT_ANGLE = 273, SPOT_EXPONENT = 274, TRANSLATION = 275, VISIBILITY = 276;
    KeyframeSequence sequence;
    AnimationController controller;
    int property;
    AnimationTrack() {}
    public AnimationTrack(KeyframeSequence s, int p) {
        if (s == null) throw new NullPointerException();
        if (p < ALPHA || p > VISIBILITY) throw new IllegalArgumentException();
        sequence = s; property = p;
    }
    void references(java.util.Vector out) {
        super.references(out);
        if (sequence != null) out.addElement(sequence);
        if (controller != null) out.addElement(controller);
    }
    public void setController(AnimationController c) { controller = c; }
    public AnimationController getController() { return controller; }
    public KeyframeSequence getKeyframeSequence() { return sequence; }
    public int getTargetProperty() { return property; }
}
