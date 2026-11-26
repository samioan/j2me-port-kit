package oracle;

/**
 * Stands in for java.lang.Runtime in the original class files: the memory figures are the native
 * runtime's constants (jrt.h Runtime), not the JVM's, so a game that records free memory (Orcs & Elves
 * measures it around its start) fingerprints the same on both sides.
 */
public class OracleRuntime {
    private static final OracleRuntime INSTANCE = new OracleRuntime();
    public static OracleRuntime getRuntime() { return INSTANCE; }
    public long freeMemory() { return 64L * 1024 * 1024; }
    public long totalMemory() { return 128L * 1024 * 1024; }
    public void gc() {}
    public void exit(int status) { throw new SecurityException("Runtime.exit"); }
}
