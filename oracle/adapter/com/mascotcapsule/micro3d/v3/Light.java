package com.mascotcapsule.micro3d.v3;

/** Oracle-only Light. */
public class Light {
    Vector3D direction = new Vector3D(0, 0, 4096);
    int dirIntensity = 4096, ambIntensity;
    public Light() {}
    public Light(Vector3D dir, int dirIntensity, int ambIntensity) {
        if (dir == null) throw new NullPointerException();
        direction = dir; this.dirIntensity = dirIntensity; this.ambIntensity = ambIntensity;
    }
    public final int getDirIntensity() { return dirIntensity; }
    public final void setDirIntensity(int p) { dirIntensity = p; }
    public final int getAmbIntensity() { return ambIntensity; }
    public final void setAmbIntensity(int p) { ambIntensity = p; }
    public final Vector3D getDirection() { return direction; }
    public final void setDirection(Vector3D v) {
        if (v == null) throw new NullPointerException();
        direction = v;
    }
}
