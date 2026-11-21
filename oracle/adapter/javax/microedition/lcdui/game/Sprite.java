package javax.microedition.lcdui.game;

import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/**
 * Oracle-only Sprite (MIDP 2.0): frames, the frame sequence, the reference pixel and the transform,
 * as the native runtime has them; painting draws nothing here. collidesWith compares bounding boxes
 * (pixel-level collision is not supported on either side).
 */
public class Sprite extends Layer {
    public static final int TRANS_NONE = 0, TRANS_ROT90 = 5, TRANS_ROT180 = 3, TRANS_ROT270 = 6, TRANS_MIRROR = 2,
        TRANS_MIRROR_ROT90 = 7, TRANS_MIRROR_ROT180 = 1, TRANS_MIRROR_ROT270 = 4;
    Image image;
    int frameW, frameH, rawFrames, refX, refY, transform, seqIndex;
    int[] sequence;

    public Sprite(Image img) { this(img, img.getWidth(), img.getHeight()); }
    public Sprite(Image img, int fw, int fh) {
        super(fw, fh);
        setImage(img, fw, fh);
    }
    public Sprite(Sprite s) {
        super(s.width, s.height);
        image = s.image; frameW = s.frameW; frameH = s.frameH; rawFrames = s.rawFrames; refX = s.refX; refY = s.refY;
        transform = s.transform; seqIndex = s.seqIndex; sequence = (int[]) s.sequence.clone();
        x = s.x; y = s.y; visible = s.visible;
    }
    public void setImage(Image img, int fw, int fh) {
        if (img == null) throw new NullPointerException();
        if (fw < 1 || fh < 1 || img.getWidth() % fw != 0 || img.getHeight() % fh != 0) throw new IllegalArgumentException();
        int frames = (img.getWidth() / fw) * (img.getHeight() / fh);
        boolean keep = sequence != null && frames >= rawFrames;
        image = img; frameW = fw; frameH = fh; rawFrames = frames;
        if (!keep) {
            sequence = new int[frames];
            for (int i = 0; i < frames; i++) sequence[i] = i;
            seqIndex = 0;
        }
        boolean swap = (transform & 4) != 0;
        width = swap ? fh : fw;
        height = swap ? fw : fh;
    }
    public void defineReferencePixel(int rx, int ry) { refX = rx; refY = ry; }
    /** Where the untransformed frame point (px, py) lands, relative to the transformed frame corner. */
    private int[] transformed(int px, int py) {
        int w = frameW, h = frameH;
        switch (transform) {
            case TRANS_NONE: return new int[]{px, py};
            case TRANS_MIRROR: return new int[]{w - 1 - px, py};
            case TRANS_MIRROR_ROT180: return new int[]{px, h - 1 - py};
            case TRANS_ROT180: return new int[]{w - 1 - px, h - 1 - py};
            case TRANS_MIRROR_ROT270: return new int[]{py, px};
            case TRANS_ROT90: return new int[]{h - 1 - py, px};
            case TRANS_ROT270: return new int[]{py, w - 1 - px};
            default: return new int[]{h - 1 - py, w - 1 - px};
        }
    }
    public void setRefPixelPosition(int rx, int ry) {
        int[] t = transformed(refX, refY);
        x = rx - t[0];
        y = ry - t[1];
    }
    public int getRefPixelX() { return x + transformed(refX, refY)[0]; }
    public int getRefPixelY() { return y + transformed(refX, refY)[1]; }
    public void setFrame(int index) {
        if (index < 0 || index >= sequence.length) throw new IndexOutOfBoundsException();
        seqIndex = index;
    }
    public final int getFrame() { return seqIndex; }
    public int getRawFrameCount() { return rawFrames; }
    public int getFrameSequenceLength() { return sequence.length; }
    public void nextFrame() { seqIndex = (seqIndex + 1) % sequence.length; }
    public void prevFrame() { seqIndex = (seqIndex + sequence.length - 1) % sequence.length; }
    public void setFrameSequence(int[] seq) {
        if (seq == null) {
            sequence = new int[rawFrames];
            for (int i = 0; i < rawFrames; i++) sequence[i] = i;
        } else {
            if (seq.length < 1) throw new IllegalArgumentException();
            for (int i = 0; i < seq.length; i++) if (seq[i] < 0 || seq[i] >= rawFrames) throw new ArrayIndexOutOfBoundsException();
            sequence = (int[]) seq.clone();
        }
        seqIndex = 0;
    }
    public void setTransform(int t) {
        if (t < 0 || t > 7) throw new IllegalArgumentException();
        int rx = getRefPixelX(), ry = getRefPixelY();
        transform = t;
        boolean swap = (t & 4) != 0;
        width = swap ? frameH : frameW;
        height = swap ? frameW : frameH;
        setRefPixelPosition(rx, ry);
    }
    public void defineCollisionRectangle(int cx, int cy, int cw, int ch) {
        if (cw < 0 || ch < 0) throw new IllegalArgumentException();
    }
    private static boolean overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh) {
        return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
    }
    public final boolean collidesWith(Sprite s, boolean pixelLevel) {
        return visible && s.visible && overlap(x, y, width, height, s.x, s.y, s.width, s.height);
    }
    public final boolean collidesWith(TiledLayer t, boolean pixelLevel) {
        return visible && t.visible && overlap(x, y, width, height, t.x, t.y, t.width, t.height);
    }
    public final boolean collidesWith(Image img, int ix, int iy, boolean pixelLevel) {
        return visible && overlap(x, y, width, height, ix, iy, img.getWidth(), img.getHeight());
    }
    public final void paint(Graphics g) {
        if (g == null) throw new NullPointerException();
    }
}
