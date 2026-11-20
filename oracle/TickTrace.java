import com.sun.jdi.*;
import com.sun.jdi.connect.*;
import com.sun.jdi.event.*;
import com.sun.jdi.request.*;
import java.io.PrintWriter;
import java.util.*;

/**
 * Launches a JVM running EngineOracle (args after "--") and records every method entry in the game's
 * classes during one tick: "class.method descriptor" per line.
 * usage: TickTrace <tick> <out> <classFilter,...> -- <jvm options and main class and args>
 * -Dwatch.fields=Class.field,...: also every write to those fields during the tick, in call order:
 * "= Class.field value @ Class.method descriptor +bytecodeIndex".
 */
public class TickTrace {
    public static void main(String[] a) throws Exception {
        int tick = Integer.parseInt(a[0]);
        String outFile = a[1];
        String[] filters = a[2].split(",");
        int sep = Arrays.asList(a).indexOf("--");
        StringBuilder opts = new StringBuilder();
        String main = null;
        List<String> rest = new ArrayList<>();
        for (int i = sep + 1; i < a.length; i++) {
            if (main == null && a[i].startsWith("-")) opts.append(a[i]).append(' ');
            else if (main == null) main = a[i];
            else rest.add(a[i]);
        }
        LaunchingConnector lc = Bootstrap.virtualMachineManager().defaultConnector();
        Map<String, Connector.Argument> args = lc.defaultArguments();
        args.get("options").setValue(opts.toString());
        StringBuilder m = new StringBuilder(main);
        for (String r : rest) m.append(' ').append(r);
        args.get("main").setValue(m.toString());
        VirtualMachine vm = lc.launch(args);
        new Thread(() -> { try { vm.process().getInputStream().transferTo(System.out); } catch (Exception e) {} }).start();
        new Thread(() -> { try { vm.process().getErrorStream().transferTo(System.err); } catch (Exception e) {} }).start();
        EventRequestManager erm = vm.eventRequestManager();
        ClassPrepareRequest cpr = erm.createClassPrepareRequest();
        cpr.addClassFilter(System.getProperty("marker.class", "EngineOracle"));
        cpr.enable();
        MethodEntryRequest mer = null;
        boolean tracing = false;
        try (PrintWriter out = new PrintWriter(outFile)) {
            while (true) {
                EventSet set = vm.eventQueue().remove();
                for (Event e : set) {
                    if (e instanceof ClassPrepareEvent) {
                        ReferenceType t = ((ClassPrepareEvent) e).referenceType();
                        Method marker = t.methodsByName("tickMarker").get(0);
                        BreakpointRequest bp = erm.createBreakpointRequest(marker.location());
                        bp.enable();
                    } else if (e instanceof BreakpointEvent) {
                        BreakpointEvent be = (BreakpointEvent) e;
                        int t = ((IntegerValue) be.thread().frame(0).getArgumentValues().get(0)).value();
                        if (t % 100 == 0 || t == tick) System.err.println("marker " + t);
                        if (t == tick && !tracing) {
                            mer = erm.createMethodEntryRequest();
                            mer.addClassExclusionFilter("java.*");
                            mer.addClassExclusionFilter("javax.*");
                            mer.addClassExclusionFilter("jdk.*");
                            mer.addClassExclusionFilter("sun.*");
                            mer.setSuspendPolicy(EventRequest.SUSPEND_EVENT_THREAD);
                            mer.enable();
                            for (String w : System.getProperty("watch.fields", "").split(",")) {
                                if (!w.contains(".")) continue;
                                String cls = w.substring(0, w.lastIndexOf('.')), name = w.substring(w.lastIndexOf('.') + 1);
                                for (ReferenceType rt : vm.classesByName(cls)) {
                                    Field f = rt.fieldByName(name);
                                    if (f == null) { System.err.println("watch: no field " + w); continue; }
                                    ModificationWatchpointRequest wr = erm.createModificationWatchpointRequest(f);
                                    wr.setSuspendPolicy(EventRequest.SUSPEND_EVENT_THREAD);
                                    wr.enable();
                                }
                            }
                            tracing = true;
                        } else if (tracing) {
                            out.flush();
                            vm.exit(0);
                            return;
                        }
                    } else if (e instanceof MethodEntryEvent) {
                        Method me = ((MethodEntryEvent) e).method();
                        if (Arrays.asList(filters).contains(me.declaringType().name()))
                        out.println(me.declaringType().name() + "." + me.name() + me.signature());
                    } else if (e instanceof ModificationWatchpointEvent) {
                        ModificationWatchpointEvent we = (ModificationWatchpointEvent) e;
                        Location at = we.location();
                        out.println("= " + we.field().declaringType().name() + "." + we.field().name() + " " + we.valueToBe()
                                    + " @ " + at.declaringType().name() + "." + at.method().name() + at.method().signature()
                                    + " +" + at.codeIndex());
                    } else if (e instanceof VMDeathEvent || e instanceof VMDisconnectEvent) {
                        return;
                    }
                }
                set.resume();
            }
        }
    }
}
