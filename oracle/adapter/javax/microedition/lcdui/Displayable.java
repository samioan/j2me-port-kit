package javax.microedition.lcdui;

/**
 * Oracle-only Displayable: the handset's canvas size comes from -Doracle.width / -Doracle.height.
 * Commands and the listener are kept for the high-level screens (Screen), which fire them from keys;
 * a Canvas's are never fired. isShown as midp.h: a Canvas unless a Screen is current.
 */
public abstract class Displayable {
    final java.util.ArrayList<Command> commands = new java.util.ArrayList<>();
    CommandListener listener;
    String title;
    public int getWidth() { return Integer.getInteger("oracle.width", 176); }
    public int getHeight() { return Integer.getInteger("oracle.height", 208); }
    public boolean isShown() { return Screen.current() ? Display.shown == this : !(this instanceof Screen); }
    public void addCommand(Command c) { if (c != null && !commands.contains(c)) commands.add(c); }
    public void removeCommand(Command c) { commands.remove(c); }
    public void setCommandListener(CommandListener l) { listener = l; }
    public String getTitle() { return title; }
    public void setTitle(String t) { title = t; }
}
