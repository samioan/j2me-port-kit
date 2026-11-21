package javax.microedition.io;

/**
 * Oracle-only Connector: a desktop port makes no network requests; every open throws an
 * IOException with the message the native runtime uses ("network unavailable"), so a game's
 * error path (Devil May Cry 3D compares the message) runs the same on both sides.
 */
public class Connector {
    public static final int READ = 1, WRITE = 2, READ_WRITE = 3;
    private Connector() {}
    public static Connection open(String name) throws java.io.IOException { return open(name, READ_WRITE, false); }
    public static Connection open(String name, int mode) throws java.io.IOException { return open(name, mode, false); }
    public static Connection open(String name, int mode, boolean timeouts) throws java.io.IOException {
        if (name == null) throw new IllegalArgumentException("null URL");
        throw new java.io.IOException("network unavailable");
    }
    public static java.io.InputStream openInputStream(String name) throws java.io.IOException { open(name); return null; }
    public static java.io.DataInputStream openDataInputStream(String name) throws java.io.IOException { open(name); return null; }
}
