package com.mascotcapsule.micro3d.v3;

/**
 * Oracle-only ActionTable: walks the .mtra the way kit/runtime/micro3d_render.cpp parseMotion does,
 * for each action's frame count (getNumFrame, 16.16 fixed point like setPosture's frame). Version 5:
 *
 *   "MT" u8 5 u8 0, u16 actions, u16 segments (the model's bones), u16[8] segments per type (0..7),
 *   u32 size; per action: u16 keyframes, per segment u8 type and its data, then u16 n and n
 *   records (u16 frame, u32 pattern bits); a 20-byte trailer.
 *   Segment types: 0 a 3x4 matrix (12 s16); 1 identity; 2 keyed translation, scale, rotation, roll;
 *   3 constant translation (3 s16), keyed rotation, constant roll (s16); 4 keyed rotation, roll;
 *   5 keyed rotation; 6 keyed translation, rotation, roll. A keyed track: u16 n, n records
 *   (u16 frame, s16 x, s16 y, s16 z), roll records (u16 frame, s16 angle).
 *
 * A file that does not walk this way throws IllegalArgumentException, as natively.
 */
public class ActionTable {
    final int[] frames;
    public ActionTable(byte[] b) {
        if (b == null) throw new NullPointerException();
        Dump.save("mtra", b);
        frames = walk(b);
    }
    public ActionTable(String name) throws java.io.IOException { this(Dump.resource(name)); }

    static int u16(byte[] b, int o) { return (b[o] & 0xff) | (b[o + 1] & 0xff) << 8; }

    private static int need(byte[] b, int p, int n) {
        if (p < 0 || p + n > b.length) throw new IllegalArgumentException("truncated MTRA file");
        return p;
    }

    private static int track(byte[] b, int p, int size) {
        need(b, p, 2);
        int n = u16(b, p);
        return need(b, p + 2, n * size) + n * size;
    }

    static int[] walk(byte[] b) {
        if (b.length < 28 || b[0] != 'M' || b[1] != 'T' || b[2] != 5) throw new IllegalArgumentException("not an MTRA version 5 file");
        int actions = u16(b, 4), segments = u16(b, 6);
        int[] out = new int[actions];
        int p = 28;
        for (int a = 0; a < actions; a++) {
            need(b, p, 2);
            out[a] = u16(b, p);
            p += 2;
            for (int s = 0; s < segments; s++) {
                need(b, p, 1);
                int type = b[p++] & 0xff;
                switch (type) {
                    case 0: p = need(b, p, 24) + 24; break;
                    case 1: break;
                    case 2: p = track(b, track(b, track(b, track(b, p, 8), 8), 8), 4); break;
                    case 3: p = track(b, need(b, p, 6) + 6, 8); p = need(b, p, 2) + 2; break;
                    case 4: p = track(b, track(b, p, 8), 4); break;
                    case 5: p = track(b, p, 8); break;
                    case 6: p = track(b, track(b, track(b, p, 8), 8), 4); break;
                    default: throw new IllegalArgumentException("unknown MTRA segment type " + type);
                }
            }
            p = track(b, p, 6);
        }
        return out;
    }

    public final void dispose() {}
    public final int getNumActions() { return frames.length; }
    public final int getNumAction() { return frames.length; }
    public final int getNumFrames(int action) { return getNumFrame(action); }
    public final int getNumFrame(int action) {
        if (action < 0 || action >= frames.length) throw new IllegalArgumentException();
        return frames[action] << 16;
    }
}
