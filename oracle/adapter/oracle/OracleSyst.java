package oracle;

/**
 * Stands in for java.lang.System inside the original class files (j2pk oracle rewrites the
 * class reference): the clock is the simulation clock the native glue drives, properties come from
 * -Doracle.sys.<key>, everything else delegates.
 */
public final class OracleSyst {
    public static long now = 1000000L;
    public static final java.io.PrintStream out = System.out;
    public static final java.io.PrintStream err = System.err;
    public static long currentTimeMillis() { return now; }
    public static void arraycopy(Object a, int b, Object c, int d, int e) { System.arraycopy(a, b, c, d, e); }
    /** oracle.sys.KEY; microedition.locale is "en" by default, as every host and the checker report. */
    public static String getProperty(String key) {
        return System.getProperty("oracle.sys." + key, "microedition.locale".equals(key) ? "en" : null);
    }
    public static void gc() {}
    public static int identityHashCode(Object o) { return System.identityHashCode(o); }
    /**
     * Class.getResourceAsStream in the game's class files (kit/java/SpinYield.java rewrites the call):
     * a resource in a folder (/d/s.bin) is not reachable through java.base, where the oracle puts the
     * root files; the data folder is also on the boot class path. A relative name resolves against
     * the class's package, as in Java. The stream is a ByteArrayInputStream over the whole file, as
     * the native runtime's (jrt.cpp Class::getResourceAsStream): a JDK BufferedInputStream skips only
     * what it has buffered, and Zombie Infection's pack reader (skip to an entry, then read) read the
     * wrong bytes in the oracle only.
     */
    public static java.io.InputStream resource(Class<?> c, String name) {
        if (name == null) throw new NullPointerException();
        String path = name;
        if (path.startsWith("/")) {
            path = path.substring(1);
        } else {
            String cn = c.getName();
            int dot = cn.lastIndexOf('.');
            if (dot > 0) path = cn.substring(0, dot).replace('.', '/') + "/" + path;
        }
        java.io.InputStream in = ClassLoader.getSystemResourceAsStream(path);
        if (in == null) in = c.getResourceAsStream(name);
        if (in == null) return null;
        try (java.io.InputStream src = in) {
            return new java.io.ByteArrayInputStream(src.readAllBytes());
        } catch (java.io.IOException e) {
            return null;
        }
    }
}
