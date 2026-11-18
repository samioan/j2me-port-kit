package javax.microedition.lcdui;

public class Display {
    public static Display getDisplay(javax.microedition.midlet.MIDlet m) { return new Display(); }
    /** The last Displayable set current (EngineOracle's canvas fallback); getCurrent() stays null, as natively. */
    public static Displayable shown;
    public void setCurrent(Displayable d) { shown = d; }
    public Displayable getCurrent() { return null; }
    public boolean vibrate(int ms) { return false; }
    public boolean flashBacklight(int ms) { return false; }
    public void callSerially(Runnable r) {}
    public int numColors() { return 65536; }
    public int numAlphaLevels() { return 256; }
    public boolean isColor() { return true; }
}
