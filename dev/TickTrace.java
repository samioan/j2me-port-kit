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
                    } else if (e instanceof VMDeathEvent || e instanceof VMDisconnectEvent) {
                        return;
                    }
                }
                set.resume();
            }
        }
    }
}
