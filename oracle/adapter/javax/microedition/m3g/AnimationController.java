package javax.microedition.m3g;

public class AnimationController extends Object3D {
    float speed = 1, weight = 1, refSequence;
    int start, end, refWorld;
    public AnimationController() {}
    public void setActiveInterval(int s, int e) {
        if (s > e) throw new IllegalArgumentException();
        start = s; end = e;
    }
    public void setPosition(float sequenceTime, int worldTime) { refSequence = sequenceTime; refWorld = worldTime; }
    public float getPosition(int worldTime) { return refSequence + speed * (worldTime - refWorld); }
    public void setSpeed(float s, int worldTime) { refSequence = getPosition(worldTime); refWorld = worldTime; speed = s; }
    public float getSpeed() { return speed; }
    public void setWeight(float w) {
        if (w < 0) throw new IllegalArgumentException();
        weight = w;
    }
    public float getWeight() { return weight; }
}
