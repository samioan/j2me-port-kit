package javax.microedition.lcdui.game;

import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/**
 * Oracle-only GameCanvas: the off-screen buffer is a no-draw Image; flushGraphics ends the tick as
 * serviceRepaints does (without the game's paint, as the native runtime's GameCanvas::flushHook);
 * key states follow the events EngineOracle reports through oracleKey.
 */
public abstract class GameCanvas extends Canvas {
    public static final int UP_PRESSED = 1 << UP, DOWN_PRESSED = 1 << DOWN, LEFT_PRESSED = 1 << LEFT,
        RIGHT_PRESSED = 1 << RIGHT, FIRE_PRESSED = 1 << FIRE, GAME_A_PRESSED = 1 << GAME_A,
        GAME_B_PRESSED = 1 << GAME_B, GAME_C_PRESSED = 1 << GAME_C, GAME_D_PRESSED = 1 << GAME_D;
    private final boolean suppressKeys;
    private int keysHeld, keysLatched;
    private Image buffer;

    protected GameCanvas(boolean suppressKeyEvents) { suppressKeys = suppressKeyEvents; }

    protected Graphics getGraphics() {
        if (buffer == null) buffer = Image.createImage(getWidth(), getHeight());
        return buffer.getGraphics();
    }
    public void flushGraphics() { oracle.OracleThread.flush(); }
    public void flushGraphics(int x, int y, int w, int h) { flushGraphics(); }
    public int getKeyStates() { int s = keysHeld | keysLatched; keysLatched = 0; return s; }
    public void paint(Graphics g) { if (buffer != null) g.drawImage(buffer, 0, 0, 20); }

    /** EngineOracle, before delivering a key event: the key-state bookkeeping; false when it is not delivered. */
    public static boolean oracleKey(Canvas canvas, int keyCode, boolean down) {
        if (!(canvas instanceof GameCanvas)) return true;
        GameCanvas gc = (GameCanvas) canvas;
        int action = canvas.getGameAction(keyCode);
        int bit = action != 0 ? 1 << action : 0;
        if (down) { gc.keysHeld |= bit; gc.keysLatched |= bit; }
        else gc.keysHeld &= ~bit;
        return !(gc.suppressKeys && bit != 0);
    }
}
