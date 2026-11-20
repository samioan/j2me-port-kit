package oracle;

/**
 * Stands in for java.util.Timer inside the original class files (j2pk oracle rewrites the class
 * reference). Each schedule starts one OracleThread running {@link Loop}: it sleeps the delay, then
 * runs the task and sleeps until the next period, on the oracle's clock. The native runtime's
 * TimerThread::run (jrt.cpp) is the same loop; a Timer's thread may be the game thread (OracleThread).
 */
public class OracleTimer {
    boolean cancelled;

    public OracleTimer() {}

    public void schedule(OracleTimerTask task, long delay) { start(task, delay, 0, false); }
    public void schedule(OracleTimerTask task, long delay, long period) { start(task, delay, period, false); }
    public void scheduleAtFixedRate(OracleTimerTask task, long delay, long period) { start(task, delay, period, true); }
    public void cancel() { cancelled = true; }

    void start(OracleTimerTask task, long delay, long period, boolean fixedRate) {
        if (task == null) throw new NullPointerException();
        if (cancelled) throw new IllegalStateException("Timer already cancelled.");
        if (delay < 0) throw new IllegalArgumentException("Negative delay.");
        if (period < 0) throw new IllegalArgumentException("Non-positive period.");
        new OracleThread(new Loop(this, task, delay, period, fixedRate)).start();
    }

    static final class Loop implements Runnable {
        final OracleTimer timer;
        final OracleTimerTask task;
        final long delay, period;
        final boolean fixedRate;

        Loop(OracleTimer timer, OracleTimerTask task, long delay, long period, boolean fixedRate) {
            this.timer = timer;
            this.task = task;
            this.delay = delay;
            this.period = period;
            this.fixedRate = fixedRate;
        }

        public void run() {
            try {
                if (delay > 0) OracleThread.sleep(delay);
                long scheduled = OracleSyst.currentTimeMillis();
                while (!timer.cancelled && !task.cancelled) {
                    long start = OracleSyst.currentTimeMillis();
                    task.scheduled = scheduled;
                    task.run();
                    if (period == 0) {  // one-shot
                        task.cancelled = true;
                        return;
                    }
                    // fixed delay: a period after this run started; fixed rate: after the last scheduled
                    scheduled = fixedRate ? scheduled + period : start + period;
                    long wait = scheduled - OracleSyst.currentTimeMillis();
                    if (wait > 0) OracleThread.sleep(wait);
                    else OracleThread.yield();
                }
            } catch (InterruptedException e) {
                // OracleThread.sleep never interrupts
            }
        }
    }
}
