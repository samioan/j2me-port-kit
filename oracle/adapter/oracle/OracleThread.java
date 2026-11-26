package oracle;

import java.util.concurrent.Semaphore;
import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Graphics;

/**
 * Stands in for java.lang.Thread inside the original class files (j2pk oracle rewrites the
 * class reference) and schedules the game thread exactly like the native glue (engine_glue.cpp):
 * yield() advances the clock 1 ms, sleep(n) max(n, 1) ms; serviceRepaints() paints and ends the
 * tick, a pending repaint() is painted (and ends the tick) at the next yield/sleep, and 100 ms of
 * clock without a paint ends a tick too. Between ticks the game thread waits for the driver.
 *
 * Other threads the game starts, by -Doracle.threads (port.json oracle.threads):
 *   services (default): each is a service thread. At each tick end, in the order they were started,
 *     each runs until its next sleep/yield (one slice), which does not advance the clock. The native
 *     glue gives its service fibers the same slices. The game thread is the canvas's own Runnable.
 *   hook: they are recorded in `others` and never run; the game's OracleHooks.boundaryHook services
 *     them at tick ends, as the native glue does. The game thread is the canvas's own Runnable,
 *     else the first one started. Use it for a thread that waits on a monitor (Object.wait).
 */
public class OracleThread {
    public static Runnable target;
    /** The game thread once EngineOracle started it: a paint from any other thread (a service thread,
     *  startApp) reaches the screen without ending the tick (engine_sched's offGameThread). */
    public static volatile java.lang.Thread gameThread;
    public static Canvas canvas;
    public static Graphics graphics;
    public static boolean repaintPending;
    public static long boundary = OracleSyst.now;
    public static final Semaphore toGame = new Semaphore(0), toHost = new Semaphore(0);
    private Runnable runnable;

    public OracleThread() {}
    public OracleThread(Runnable r) { runnable = r; }
    /** Other threads the game starts (the native glue services them at tick ends, see boundaryHook). */
    public static final java.util.List<Runnable> others = new java.util.ArrayList<>();
    /** Runs at every tick end, before the driver resumes: game-specific service of other threads. */
    public static Runnable boundaryHook;
    static final class Service {
        final Semaphore go = new Semaphore(0), done = new Semaphore(0);
        volatile boolean finished;
    }
    static final java.util.List<Service> services = new java.util.ArrayList<>();
    static final ThreadLocal<Service> current = new ThreadLocal<>();

    static final boolean HOOK = "hook".equals(System.getProperty("oracle.threads"));
    /** oracle.frame_ms: a tick that ends with a paint lasts at least this long (engine_sched's Config::frameMs). */
    static final long FRAME_MS = Long.getLong("oracle.frame_ms", 0L);

    public void start() {
        if (HOOK) {
            // the game thread is the canvas's own Runnable (a MIDlet may start another thread before
            // it, N.O.V.A. Legacy); without one, the first thread started. The others keep start order.
            if (runnable instanceof Canvas && !(target instanceof Canvas)) {
                if (target != null) others.add(0, target);
                target = runnable;
            } else if (target == null) target = runnable;
            else others.add(runnable);
            return;
        }
        // the game thread is the canvas's own (others may be started before it), the MIDlet's own
        // (a MIDlet that implements Runnable), or a Timer's thread (OracleTimer.Loop) for a game run
        // by java.util.Timer, as the native glue's isGameThread
        if (target == null && (runnable instanceof Canvas || runnable instanceof javax.microedition.midlet.MIDlet
                               || runnable instanceof OracleTimer.Loop)) {
            target = runnable;
            return;
        }
        others.add(runnable);
        final Service s = new Service();
        final Runnable r = runnable;
        java.lang.Thread t = new java.lang.Thread(() -> {
            s.go.acquireUninterruptibly();
            current.set(s);
            try {
                r.run();
            } catch (Throwable e) {
                // an uncaught exception ends only that thread
            }
            s.finished = true;
            s.done.release();
        });
        t.setDaemon(true);
        t.start();
        services.add(s);
    }

    /** A service thread's sleep/yield: its slice ends. */
    static boolean serviceBlock() {
        Service s = current.get();
        if (s == null) return false;
        s.done.release();
        s.go.acquireUninterruptibly();
        return true;
    }

    static void runServices() {
        for (Service s : new java.util.ArrayList<>(services)) {
            if (s.finished) continue;
            s.go.release();
            s.done.acquireUninterruptibly();
        }
    }
    public void setPriority(int p) {}
    public boolean isAlive() { return true; }
    public void join() {}
    public static OracleThread currentThread() { return new OracleThread(); }
    /** A fixed count (the native runtime's Thread::activeCount): the number of live threads is the
     *  scheduler's business, not the game's. */
    public static int activeCount() { return 1; }

    /**
     * oracle.input=block: key and touch events of the tick, run at the game thread's next sleep or
     * yield (on a phone the event thread delivers them while the game thread waits) instead of at the
     * tick start. The native glue's sched::deliver queues them the same way (Config::inputAtBlock).
     */
    public static final java.util.List<Runnable> pendingInput = new java.util.ArrayList<>();

    static void runInput() {
        if (pendingInput.isEmpty()) return;
        java.util.List<Runnable> run = new java.util.ArrayList<>(pendingInput);
        pendingInput.clear();
        for (Runnable r : run) r.run();
    }

    public static void yield() {
        if (serviceBlock()) return;
        runInput();
        OracleSyst.now += 1;
        afterBlock();
    }

    public static void sleep(long ms) throws InterruptedException {
        if (serviceBlock()) return;
        runInput();
        OracleSyst.now += Math.max(ms, 1);
        afterBlock();
    }

    static void afterBlock() {
        if (repaintPending && canvas != null) {
            paintNow(canvas);
            frameFloor();
            endTick();
        } else if (OracleSyst.now - boundary >= 100) {
            endTick();
        }
    }

    public static void service(Canvas c) {
        paintNow(c);
        if (offGameThread()) return; // from a service thread or startApp: paint only (engine_sched the same)
        frameFloor();
        endTick();
    }

    static void frameFloor() {
        if (FRAME_MS > 0 && OracleSyst.now - boundary < FRAME_MS) OracleSyst.now = boundary + FRAME_MS;
    }

    /** GameCanvas.flushGraphics: the buffer reaches the screen (nothing to draw here) and the tick ends. */
    public static void flush() {
        repaintPending = false;
        // from a service thread (Galaxy on Fire's loading screen): the buffer reaches the screen and
        // the thread goes on; only the game thread's flush ends the tick (engine_sched the same)
        if (offGameThread()) return;
        frameFloor();
        endTick();
    }

    static boolean offGameThread() { return current.get() != null || java.lang.Thread.currentThread() != gameThread; }

    static void paintNow(Canvas c) {
        repaintPending = false;
        graphics.oracleReset();
        try {
            c.oraclePaint(graphics);
        } catch (RuntimeException e) {
            // paint runs on the event thread on the phone; its exceptions do not reach the game thread
        }
    }

    public static void endTick() {
        runServices();
        if (boundaryHook != null) boundaryHook.run();
        boundary = OracleSyst.now;
        toHost.release();
        toGame.acquireUninterruptibly();
    }
}
