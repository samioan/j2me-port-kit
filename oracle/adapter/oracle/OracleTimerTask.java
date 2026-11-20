package oracle;

/**
 * Stands in for java.util.TimerTask inside the original class files (j2pk oracle rewrites the class
 * reference, so a game's task extends this). The native runtime's TimerTask (jrt.h) is the same.
 */
public abstract class OracleTimerTask implements Runnable {
    boolean cancelled;
    long scheduled;

    protected OracleTimerTask() {}

    public abstract void run();

    public boolean cancel() {
        boolean was = !cancelled;
        cancelled = true;
        return was;
    }

    public long scheduledExecutionTime() { return scheduled; }
}
