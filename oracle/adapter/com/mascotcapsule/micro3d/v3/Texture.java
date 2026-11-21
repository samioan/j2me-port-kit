package com.mascotcapsule.micro3d.v3;

/** Oracle-only Texture: the BMP data is kept, not decoded. */
public class Texture {
    final boolean forModel;
    public Texture(byte[] b, boolean isForModel) {
        if (b == null) throw new NullPointerException();
        Dump.save("bmp", b);
        forModel = isForModel;
    }
    public Texture(String name, boolean isForModel) throws java.io.IOException { this(Dump.resource(name), isForModel); }
    public final void dispose() {}
}
