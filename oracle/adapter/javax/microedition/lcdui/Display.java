package javax.microedition.lcdui;

public class Display {
    public static Display getDisplay(javax.microedition.midlet.MIDlet m) { return new Display(); }
    /** The last Displayable set current (EngineOracle's canvas fallback), and getCurrent() as natively (midp.h). */
    public static Displayable shown;
    public void setCurrent(Displayable d) { shown = d; }
    public Displayable getCurrent() { return shown; }
    public boolean vibrate(int ms) { return false; }
    public boolean flashBacklight(int ms) { return false; }
    /**
     * callSerially: the calls run in order on the game thread once its run() returns (EngineOracle),
     * as on a phone's event thread; Devil May Cry 3D runs every frame this way. engine_sched.cpp's
     * game thread does the same with Display::serial.
     */
    public static final java.util.ArrayDeque<Runnable> serial = new java.util.ArrayDeque<>();
    public void callSerially(Runnable r) { if (r != null) serial.add(r); }
    public int numColors() { return 65536; }
    public int numAlphaLevels() { return 256; }
    public boolean isColor() { return true; }
}
