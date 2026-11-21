package javax.microedition.m3g;

public class KeyframeSequence extends Object3D {
    public static final int CONSTANT = 192, LINEAR = 176, LOOP = 193, SLERP = 177, SPLINE = 178, SQUAD = 179, STEP = 180;
    int keyframes, components, interpolation, duration, repeat = CONSTANT, first, last;
    KeyframeSequence() {}
    public KeyframeSequence(int n, int c, int i) {
        if (n < 1 || c < 1 || i < LINEAR || i > STEP) throw new IllegalArgumentException();
        keyframes = n; components = c; interpolation = i; last = n - 1;
    }
    public void setKeyframe(int index, int time, float[] value) {
        if (value == null) throw new NullPointerException();
        if (index < 0 || index >= keyframes) throw new IndexOutOfBoundsException();
        if (time < 0 || value.length < components) throw new IllegalArgumentException();
    }
    public void setValidRange(int f, int l) {
        if (f < 0 || f >= keyframes || l < 0 || l >= keyframes) throw new IndexOutOfBoundsException();
        first = f; last = l;
    }
    public void setDuration(int d) {
        if (d <= 0) throw new IllegalArgumentException();
        duration = d;
    }
    public int getDuration() { return duration; }
    public void setRepeatMode(int m) {
        if (m != CONSTANT && m != LOOP) throw new IllegalArgumentException();
        repeat = m;
    }
    public int getRepeatMode() { return repeat; }
    public int getKeyframeCount() { return keyframes; }
    public int getComponentCount() { return components; }
    public int getInterpolationType() { return interpolation; }
}
