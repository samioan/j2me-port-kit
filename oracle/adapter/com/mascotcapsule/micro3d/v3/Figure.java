package com.mascotcapsule.micro3d.v3;

/** Oracle-only Figure: the .mbac data is kept, not drawn; the pattern count comes from its header. */
public class Figure {
    final byte[] data;
    Texture[] textures;
    int selected, pattern;
    public Figure(byte[] b) {
        if (b == null) throw new NullPointerException();
        Dump.save("mbac", b);
        if (b.length < 4 || b[0] != 'M' || b[1] != 'B') throw new IllegalArgumentException("not an MBAC file");
        data = b;
    }
    public Figure(String name) throws java.io.IOException { this(Dump.resource(name)); }
    public final void dispose() {}
    public final void setPosture(ActionTable act, int action, int frame) {
        if (act == null) throw new NullPointerException();
        if (action < 0 || action >= act.frames.length) throw new IllegalArgumentException();
    }
    public final Texture getTexture() { return textures == null ? null : textures[selected]; }
    public final void setTexture(Texture t) {
        if (t == null) throw new NullPointerException();
        textures = new Texture[]{t};
        selected = 0;
    }
    public final void setTexture(Texture[] t) {
        if (t == null) throw new NullPointerException();
        textures = t;
        selected = 0;
    }
    public final int getNumTextures() { return textures == null ? 0 : textures.length; }
    public final void selectTexture(int index) {
        if (textures == null || index < 0 || index >= textures.length) throw new IllegalArgumentException();
        selected = index;
    }
    public final int getNumPattern() { return data.length >= 26 && data[2] >= 4 ? ActionTable.u16(data, 22) : 0; }
    public final void setPattern(int index) { pattern = index; }
}
