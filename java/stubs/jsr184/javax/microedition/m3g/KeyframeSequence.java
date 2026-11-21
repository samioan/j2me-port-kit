package javax.microedition.m3g;

/** Compile-time stub (j2pk reference): API signatures only, no behaviour. */
public class KeyframeSequence extends Object3D {
    public static final int CONSTANT = 192, LINEAR = 176, LOOP = 193, SLERP = 177, SPLINE = 178, SQUAD = 179, STEP = 180;
    public KeyframeSequence(int numKeyframes, int numComponents, int interpolation) {}
    public void setKeyframe(int index, int time, float[] value) {}
    public void setValidRange(int first, int last) {}
    public void setDuration(int duration) {}
    public int getDuration() { return 0; }
    public void setRepeatMode(int mode) {}
}
