package oracle;

/** Stands in for java.util.Random in the original class files: new Random() is seeded from the game
 * clock, as the native runtime's Random() is (System.currentTimeMillis). */
public class OracleRandom extends java.util.Random {
    public OracleRandom() { super(OracleSyst.now); }
    public OracleRandom(long seed) { super(seed); }
}
