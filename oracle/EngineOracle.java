import java.io.PrintWriter;
import java.lang.reflect.Array;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Runs the ORIGINAL class files of a game and prints a fingerprint of every static field of its
 * classes, the canvas's fields and every game object held in static fields after each tick. The
 * native engine_check prints the same fingerprints from the translated C++; j2pk oracle diffs them.
 * Drawing is a no-op (adapter/).
 *
 * The game comes from system properties that j2pk oracle passes from port.json's "oracle" block:
 *   oracle.classes         fingerprint order (original names): per class its statics, and the canvas's
 *                          instance fields right after the canvas class's statics
 *   oracle.object_classes  further game classes, counted only when objects are walked (e.g. the MIDlet)
 *   oracle.midlet          the MIDlet class; oracle.canvas the game canvas (a MIDlet static, else what
 *                          startApp set current)
 *   oracle.state           the canvas's static int state field, alternatives separated by '|'; or
 *                          Class.field for a static int of another class (original names)
 *   oracle.walk_canvas_objects  true: also the fields of game objects the canvas's fields hold (and
 *                          1-D arrays of them), for a game whose state lives in its MIDlet or another
 *                          object reached from the canvas rather than in statics
 *   oracle.pointer         "" (keys only), "direct" or "portrait" (touches arrive as (height - y, x),
 *                          the way the native glue sends them to a portrait phone game), or "rotated"
 *                          (a portrait screen showing a landscape picture turned a quarter turn: the
 *                          script's landscape (x, y) arrives as (width - y, x); the glue turns them)
 *   oracle.stop_on_destroy "true": the trace ends when the game calls notifyDestroyed
 *   oracle.threads         "services" or "hook" (see oracle.OracleThread)
 *   oracle.input           "" (key and touch events run at the tick start) or "block": they run at
 *                          the game thread's next sleep/yield (oracle.OracleThread.pendingInput), for a
 *                          game that clears its key latch right after painting (Devil May Cry 4)
 *   oracle.audio           "" (one audio channel: a sound stops the one playing) or "mixed": sampled
 *                          audio (WAV) on a channel of its own beside the music, for a handset that
 *                          mixed them (adapter com.nokia.mid.sound.Sound; native midp.h g_audioMixed)
 *   oracle.ignore          Class.field (statics and the canvas's fields) hashed by array length only:
 *                          what the original cannot reproduce here, such as pixels read back with getRGB.
 *                          Class.field:DESC (e.au:[I) names one of several same-named fields
 *   oracle.width/height    the handset's screen
 *   oracle.names           e=Game,... runs the recompiled reference source instead of the original
 *                          class files (to tell decompiler artifacts from translation problems)
 * Real per-game code (servicing a thread the native glue drives by hand, say) goes in the game's
 * tools/oracle/OracleHooks.java: public static void install(Map<String, Class<?>> classes, Object canvas),
 * called once after startApp; classes are keyed by original name.
 *
 * The game's own thread runs on a Java thread scheduled by oracle.OracleThread exactly like the
 * native fiber: a tick ends at each paint, or after 100 ms of game clock without one. Events are
 * delivered between ticks, while the game thread waits.
 *
 * usage: EngineOracle <script|-> <ticks> <seed> <trace> [dumpTick dumpFile]
 *   script lines: "<tick> <+|-> <key>" or "<tick> <P|R|D> <x> <y>"
 */
public final class EngineOracle {
    static final long SEED = 1469598103934665603L, PRIME = 1099511628211L;
    static final Map<String, String> NAMES = new java.util.HashMap<>();
    static {
        String spec = System.getProperty("oracle.names", "");
        for (String kv : spec.split(",")) if (kv.contains("=")) NAMES.put(kv.split("=")[0], kv.split("=")[1]);
    }
    static String n(String original) { return NAMES.getOrDefault(original, original); }
    static List<String> list(String prop) {
        List<String> out = new ArrayList<>();
        for (String s : System.getProperty(prop, "").split(",")) if (!s.trim().isEmpty()) out.add(s.trim());
        return out;
    }
    static String required(String prop) {
        String v = System.getProperty(prop);
        if (v == null || v.isEmpty()) throw new IllegalArgumentException("missing -D" + prop + " (port.json oracle block)");
        return v;
    }
    static final List<String> ORDER = list("oracle.classes");
    static final List<String> GAME_CLASSES = new ArrayList<>();
    static final java.util.Set<String> IGNORE = new java.util.HashSet<>(list("oracle.ignore"));
    static {
        for (String c : ORDER) GAME_CLASSES.add(n(c));
        for (String c : list("oracle.object_classes")) GAME_CLASSES.add(n(c));
    }
    static long hash;
    static PrintWriter lines;
    static String prefix;

    static long mix(long h, long v) { return (h ^ v) * PRIME; }

    static long value(Object v) {
        if (v == null) return 0;
        if (v instanceof Integer) return (Integer) v;
        if (v instanceof Long) return (Long) v;
        if (v instanceof Short) return (Short) v;
        if (v instanceof Byte) return (Byte) v;
        if (v instanceof Character) return (Character) v;
        if (v instanceof Boolean) return ((Boolean) v) ? 1 : 0;
        // floats by their bits, one NaN (the native StateSink::value(jfloat / jdouble))
        if (v instanceof Float) return Float.floatToIntBits((Float) v) & 0xffffffffL;
        if (v instanceof Double) return Double.doubleToLongBits((Double) v);
        if (v instanceof String) {
            String s = (String) v;
            long h = mix(SEED, s.length());
            for (int i = 0; i < s.length(); i++) h = mix(h, s.charAt(i));
            return h;
        }
        if (v.getClass().isArray()) {
            int n = Array.getLength(v);
            long h = mix(SEED, n);
            if (v instanceof int[]) { for (int x : (int[]) v) h = mix(h, x); }
            else if (v instanceof byte[]) { for (byte x : (byte[]) v) h = mix(h, x); }
            else if (v instanceof short[]) { for (short x : (short[]) v) h = mix(h, x); }
            else if (v instanceof boolean[]) { for (boolean x : (boolean[]) v) h = mix(h, x ? 1 : 0); }
            else if (v instanceof char[]) { for (char x : (char[]) v) h = mix(h, x); }
            else if (v instanceof long[]) { for (long x : (long[]) v) h = mix(h, x); }
            else if (v instanceof float[]) { for (float x : (float[]) v) h = mix(h, Float.floatToIntBits(x) & 0xffffffffL); }
            else if (v instanceof double[]) { for (double x : (double[]) v) h = mix(h, Double.doubleToLongBits(x)); }
            else for (int i = 0; i < n; i++) h = mix(h, value(Array.get(v, i)));
            return h;
        }
        return 1;
    }

    static String elements(Object v) {
        if (v == null || !v.getClass().isArray() || !v.getClass().getComponentType().isPrimitive() || Array.getLength(v) > 4096) return "";
        StringBuilder sb = new StringBuilder(" [");
        for (int i = 0; i < Array.getLength(v); i++) {
            if (i > 0) sb.append(',');
            Object e = Array.get(v, i);
            sb.append(e instanceof Boolean ? ((Boolean) e ? 1 : 0) : e instanceof Character ? (int) (Character) e : ((Number) e).longValue());
        }
        return sb.append(']').toString();
    }

    /** A field type's JVM descriptor (I, [I, Ljava/lang/String;), for oracle.ignore's Class.field:DESC. */
    static String descriptor(Class<?> c) {
        if (c.isArray()) return c.getName().replace('.', '/');
        if (c == int.class) return "I";
        if (c == long.class) return "J";
        if (c == boolean.class) return "Z";
        if (c == byte.class) return "B";
        if (c == short.class) return "S";
        if (c == char.class) return "C";
        if (c == float.class) return "F";
        if (c == double.class) return "D";
        return "L" + c.getName().replace('.', '/') + ";";
    }

    static void put(Field f, Object owner) throws Exception {
        Object v = f.get(owner);
        if (!IGNORE.isEmpty() && (IGNORE.contains(prefix + f.getName()) || IGNORE.contains(prefix + f.getName() + ":" + descriptor(f.getType())))) {
            long x = v == null ? 0 : v.getClass().isArray() ? mix(SEED, Array.getLength(v)) : 0;
            hash = mix(hash, x);
            if (lines != null) lines.println(prefix + f.getName() + "=" + Long.toUnsignedString(x) + " (ignored)");
            return;
        }
        long x = value(v);
        hash = mix(hash, x);
        if (lines != null) lines.println(prefix + f.getName() + "=" + Long.toUnsignedString(x) + elements(f.get(owner)));
    }

    // oracle.fieldOrder: "Class f1 f2 ..." lines, each class's fields in the ORIGINAL class file's order
    // (j2pk bisect, for recompiled reference source whose decompiler declared them in another order)
    static final Map<String, List<String>> FIELD_ORDER = new HashMap<>();
    static {
        String path = System.getProperty("oracle.fieldOrder", "");
        if (!path.isEmpty()) {
            try {
                for (String line : java.nio.file.Files.readAllLines(java.nio.file.Paths.get(path))) {
                    String[] p = line.trim().split("\\s+");
                    if (p.length > 0 && !p[0].isEmpty()) FIELD_ORDER.put(p[0], Arrays.asList(p).subList(1, p.length));
                }
            } catch (java.io.IOException e) {
                throw new IllegalStateException(e);
            }
        }
    }

    static List<Field> fields(Class<?> c, boolean statics) {
        List<Field> out = new ArrayList<>();
        for (Field f : c.getDeclaredFields()) {
            if (Modifier.isStatic(f.getModifiers()) != statics) continue;
            f.setAccessible(true);
            out.add(f);
        }
        List<String> order = FIELD_ORDER.get(c.getName());
        if (order != null) {
            out.sort(Comparator.comparingInt(f -> {
                int i = order.indexOf(f.getName());
                return i < 0 ? Integer.MAX_VALUE : i;
            }));
        }
        return out;
    }

    static boolean gameClass(Class<?> c) { return c != null && GAME_CLASSES.contains(c.getName()); }

    static void putObject(Object o) throws Exception {
        List<Class<?>> chain = new ArrayList<>();
        for (Class<?> c = o.getClass(); gameClass(c); c = c.getSuperclass()) chain.add(0, c);
        for (Class<?> c : chain) for (Field x : fields(c, false)) put(x, o);
    }

    /** Game objects held in static fields of c (and 1-D arrays of them), as J2Cpp's portDumpObjects. */
    static void putObjects(Class<?> c) throws Exception {
        for (Field f : fields(c, true)) {
            Object v = f.get(null);
            if (v == null) continue;
            if (gameClass(f.getType())) {
                prefix = c.getName() + "." + f.getName() + ".";
                putObject(v);
            } else if (f.getType().isArray() && gameClass(f.getType().getComponentType())) {
                Object[] a = (Object[]) v;
                for (int i = 0; i < a.length; i++) {
                    if (a[i] == null) continue;
                    prefix = c.getName() + "." + f.getName() + "[" + i + "].";
                    putObject(a[i]);
                }
            }
        }
    }

    /** Game objects held in the canvas's fields (and 1-D arrays of them), as J2Cpp's portDumpFieldObjects. */
    static void putFieldObjects(Object owner, List<Field> ownerFields) throws Exception {
        for (Field f : ownerFields) {
            Object v = f.get(owner);
            if (v == null) continue;
            String label = f.getDeclaringClass().getName() + "." + f.getName();
            if (gameClass(f.getType())) {
                prefix = label + ".";
                putObject(v);
            } else if (f.getType().isArray() && gameClass(f.getType().getComponentType())) {
                Object[] a = (Object[]) v;
                for (int i = 0; i < a.length; i++) {
                    if (a[i] == null) continue;
                    prefix = label + "[" + i + "].";
                    putObject(a[i]);
                }
            }
        }
    }

    static Field field(Class<?> c, String name) throws Exception {
        Field f = c.getDeclaredField(name);
        f.setAccessible(true);
        return f;
    }

    /** The method declared by c or the nearest superclass (the canvas may inherit an input handler). */
    static Method method(Class<?> c, String name, Class<?>... params) throws Exception {
        for (Class<?> k = c; k != null; k = k.getSuperclass()) {
            try {
                Method m = k.getDeclaredMethod(name, params);
                m.setAccessible(true);
                return m;
            } catch (NoSuchMethodException e) {
                // try the superclass
            }
        }
        throw new NoSuchMethodException(c.getName() + "." + name);
    }

    /** Called before every tick; a debugger can break here (tools: method-entry tracing of one tick). */
    static void tickMarker(int tick) {
    }

    public static void main(String[] args) throws Exception {
        String script = args[0];
        int ticks = Integer.parseInt(args[1]);
        long seed = Long.parseLong(args[2]);
        int dumpTick = args.length > 5 ? Integer.parseInt(args[4]) : -1;
        String dumpFile = args.length > 5 ? args[5] : null;
        int width = Integer.getInteger("oracle.width", 176), height = Integer.getInteger("oracle.height", 208);
        String pointer = System.getProperty("oracle.pointer", "");
        boolean stopOnDestroy = Boolean.getBoolean("oracle.stop_on_destroy");

        List<String[]> events = new ArrayList<>();
        if (!script.equals("-"))
            for (String line : Files.readAllLines(Paths.get(script))) {
                String[] p = line.trim().split("\\s+");
                if (p.length >= 3) events.add(p);
            }

        ClassLoader boot = null;
        Class<?> scheduler = Class.forName("oracle.OracleThread", true, boot);
        field(scheduler, "graphics").set(null, new javax.microedition.lcdui.Graphics(width, height));
        Class<?> midletClass = Class.forName(n(required("oracle.midlet")), true, boot);
        Object midlet = midletClass.getDeclaredConstructor().newInstance();
        // loaded, not initialized: the JVM initializes the canvas class when startApp makes the canvas
        // (Orcs & Elves' canvas initializer reads the MIDlet startApp sets)
        Class<?> game = Class.forName(n(required("oracle.canvas")), false, boot);
        Method startApp = midletClass.getDeclaredMethod("startApp");
        startApp.setAccessible(true);
        startApp.invoke(midlet); // creates the canvas, starts the game thread, setCurrent
        Object canvas = null;
        for (Field f : fields(midletClass, true)) if (f.getType() == game) canvas = f.get(null);
        if (canvas == null && game.isInstance(javax.microedition.lcdui.Display.shown)) canvas = javax.microedition.lcdui.Display.shown;
        if (canvas == null) throw new IllegalStateException("the canvas " + game.getName() + " is neither in a static field of "
                                                            + midletClass.getName() + " nor set current by startApp");
        field(scheduler, "canvas").set(null, canvas);
        // oracle.show_notify: the phone calls showNotify when setCurrent shows the canvas (games that
        // start their thread there); the glue does the same after startApp (gen/game_port.h)
        if ("true".equals(System.getProperty("oracle.show_notify"))) {
            Method show = method(game, "showNotify");
            show.invoke(canvas);
        }
        Method keyPressed = method(game, "keyPressed", int.class), keyReleased = method(game, "keyReleased", int.class);
        Method pPressed = null, pReleased = null, pDragged = null;
        if (!pointer.isEmpty()) {
            pPressed = method(game, "pointerPressed", int.class, int.class);
            pReleased = method(game, "pointerReleased", int.class, int.class);
            pDragged = method(game, "pointerDragged", int.class, int.class);
        }
        List<Class<?>> all = new ArrayList<>();
        Map<String, Class<?>> byName = new LinkedHashMap<>();
        for (String c : ORDER) {
            Class<?> k = Class.forName(n(c), true, boot);
            all.add(k);
            byName.put(c, k);
        }
        for (String c : list("oracle.object_classes")) byName.put(c, Class.forName(n(c), true, boot));
        byName.put(required("oracle.midlet"), midletClass);
        byName.put(required("oracle.canvas"), game);

        try {
            Class<?> hooks = Class.forName("OracleHooks", true, boot);
            Method install = hooks.getDeclaredMethod("install", Map.class, Object.class);
            install.setAccessible(true);
            install.invoke(null, byName, canvas);
        } catch (ClassNotFoundException e) {
            // no game hooks
        }

        final Runnable target = (Runnable) field(scheduler, "target").get(null);
        final boolean[] done = {false};
        java.util.concurrent.Semaphore toGame = (java.util.concurrent.Semaphore) field(scheduler, "toGame").get(null);
        java.util.concurrent.Semaphore toHost = (java.util.concurrent.Semaphore) field(scheduler, "toHost").get(null);
        Thread thread = new Thread(() -> {
            toGame.acquireUninterruptibly();
            try {
                target.run();
                // Display.callSerially calls, in order (an exception ends that call only)
                for (Runnable next; (next = javax.microedition.lcdui.Display.serial.poll()) != null;) {
                    try {
                        next.run();
                    } catch (RuntimeException e) {
                        System.err.println("uncaught in callSerially: " + e);
                    }
                }
            } catch (Throwable t) {
                System.err.println("game thread ended: " + t);
                StackTraceElement[] st = t.getStackTrace(); // where, in the original's names
                for (int i = 0; i < Math.min(st.length, 12); i++) System.err.println("    at " + st[i]);
            }
            done[0] = true;
            toHost.release();
        });
        thread.setDaemon(true);
        field(scheduler, "gameThread").set(null, thread); // paints from other threads do not end ticks
        thread.start();

        Field state = null;
        for (String name : System.getProperty("oracle.state", "").split("\\|")) {
            // "field" (the canvas's) or "Class.field": a static int (original names)
            Class<?> owner = game;
            if (name.contains(".")) {
                owner = Class.forName(n(name.substring(0, name.indexOf('.'))), true, boot);
                name = name.substring(name.indexOf('.') + 1);
            }
            for (Field f : fields(owner, true)) if (f.getName().equals(name) && f.getType() == int.class) state = f;
        }
        // the canvas's instance fields, inherited game-class fields first (as J2Cpp's portDumpFields)
        boolean walkCanvas = Boolean.getBoolean("oracle.walk_canvas_objects");
        List<Field> gameFields = new ArrayList<>();
        List<Class<?>> canvasChain = new ArrayList<>();
        for (Class<?> k = game; k == game || gameClass(k); k = k.getSuperclass()) canvasChain.add(0, k);
        for (Class<?> k : canvasChain) gameFields.addAll(fields(k, false));
        boolean inputAtBlock = "block".equals(System.getProperty("oracle.input"));
        try (PrintWriter trace = new PrintWriter(Files.newBufferedWriter(Paths.get(args[3]), StandardCharsets.UTF_8))) {
            for (int t = 0; t < ticks; t++) {
                tickMarker(t);
                for (String[] ev : events) {
                    if (Integer.parseInt(ev[0]) != t) continue;
                    // the call: now, or with oracle.input=block at the game thread's next sleep/yield
                    // (OracleThread.pendingInput; the native glue's sched::deliver does the same)
                    final Method call;
                    final Object[] callArgs;
                    // a high-level screen (Form, Alert) is current: a key goes to it, not the canvas
                    // (the native glue's sched::screenKey, checked when the host sends the key)
                    if ((ev[1].equals("+") || ev[1].equals("-")) && javax.microedition.lcdui.Screen.current()) {
                        final javax.microedition.lcdui.Screen screen = (javax.microedition.lcdui.Screen) javax.microedition.lcdui.Display.shown;
                        final int code = Integer.parseInt(ev[2]);
                        final boolean down = ev[1].equals("+");
                        final String label = String.join(" ", ev);
                        Runnable event = () -> {
                            try {
                                screen.oracleKey(code, down);
                            } catch (RuntimeException e) {
                                System.err.println("uncaught in event " + label + ": " + e);
                            }
                        };
                        if (inputAtBlock && !done[0]) oracle.OracleThread.pendingInput.add(event);
                        else event.run();
                        continue;
                    }
                    switch (ev[1]) {
                        case "+":
                            call = oracleKey(canvas, Integer.parseInt(ev[2]), true) ? keyPressed : null;
                            callArgs = new Object[]{Integer.parseInt(ev[2])};
                            break;
                        case "-":
                            call = oracleKey(canvas, Integer.parseInt(ev[2]), false) ? keyReleased : null;
                            callArgs = new Object[]{Integer.parseInt(ev[2])};
                            break;
                        default: {
                            if (pPressed == null) throw new IllegalStateException("pointer event in the script, but oracle.pointer is not set");
                            int x = Integer.parseInt(ev[2]), y = Integer.parseInt(ev[3]);
                            call = ev[1].equals("P") ? pPressed : ev[1].equals("R") ? pReleased : pDragged;
                            callArgs = pointer.equals("portrait") ? new Object[]{height - y, x}
                                : pointer.equals("rotated") ? new Object[]{width - y, x} : new Object[]{x, y};
                        }
                    }
                    if (call == null) continue;
                    final Object receiver = canvas;
                    final String label = String.join(" ", ev);
                    Runnable event = () -> {
                        // an exception from an event handler ends that call only (the phone's event
                        // thread, and engine_sched's deliver, log it and go on)
                        try {
                            call.invoke(receiver, callArgs);
                        } catch (java.lang.reflect.InvocationTargetException e) {
                            System.err.println("uncaught in event " + label + ": " + e.getCause());
                        } catch (IllegalAccessException e) {
                            throw new IllegalStateException(e);
                        }
                    };
                    if (inputAtBlock && !done[0]) oracle.OracleThread.pendingInput.add(event);
                    else event.run();
                }
                if (!done[0]) {
                    toGame.release();
                    toHost.acquireUninterruptibly();
                }
                boolean dump = t == dumpTick;
                if (dump) lines = new PrintWriter(Files.newBufferedWriter(Paths.get(dumpFile), StandardCharsets.UTF_8));
                hash = SEED;
                for (int k = 0; k < ORDER.size(); k++) {
                    Class<?> c = all.get(k);
                    prefix = ORDER.get(k) + ".";
                    for (Field x : fields(c, true)) put(x, null);
                    if (c == game) for (Field x : gameFields) put(x, canvas);
                }
                for (Class<?> c : all) putObjects(c);
                if (walkCanvas) putFieldObjects(canvas, gameFields);
                if (dump) { lines.close(); lines = null; }
                trace.println(t + " " + Long.toUnsignedString(hash) + " " + (state == null ? 0 : state.getInt(null)));
                if (done[0] || (stopOnDestroy && javax.microedition.midlet.MIDlet.destroyed)) break;
            }
        }
        System.exit(0);
    }

    /** GameCanvas key states (getKeyStates) see every key event; false when the canvas suppresses it. */
    static boolean oracleKey(Object canvas, int key, boolean down) {
        return !(canvas instanceof javax.microedition.lcdui.Canvas)
            || javax.microedition.lcdui.game.GameCanvas.oracleKey((javax.microedition.lcdui.Canvas) canvas, key, down);
    }
}
