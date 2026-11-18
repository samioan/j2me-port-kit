import java.io.*;
import java.nio.file.*;
import java.util.*;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;
import org.objectweb.asm.commons.*;
import org.objectweb.asm.tree.analysis.*;

/**
 * Prepares a game's class files for the decompiler; every step leaves the program's behaviour
 * unchanged, and only the decompile input changes (the oracle keeps running the original classes).
 *
 *   java -cp asm*.jar;. PrepareClasses IN_DIR OUT_DIR LOG [--split] [--map NAMES]
 *
 * --map NAMES  "old new" internal names per line: moves classes (ASM's remapper rewrites every
 *              reference). Used to put a JAR whose classes span several packages into one default
 *              package, which Java source needs (a named package cannot see the default one).
 * --split      splits local-variable slots an optimizer reused for unrelated values, so the
 *              decompiler sees one variable per value: with ASM's data-flow analyzer, the stores
 *              (and parameters) that reach each load form a "web"; a slot holding more than one web
 *              keeps the parameter's web (or its first) and the others move to fresh slots. It also
 *              casts null receivers (castNullReceivers).
 */
public final class PrepareClasses {
    static final class Web { int slot, size = 1; boolean param; int first = Integer.MAX_VALUE; Web parent = this;
        Web root() { Web w = this; while (w.parent != w) w = w.parent = w.parent.parent; return w; } }

    /** Parameters get a marker instruction so a merge of a parameter and a store keeps both. */
    static final class Interp extends SourceInterpreter {
        final Map<Integer, InsnNode> params = new HashMap<>();
        Interp() { super(Opcodes.ASM9); }
        @Override public SourceValue newParameterValue(boolean isInstanceMethod, int local, Type type) {
            InsnNode marker = params.computeIfAbsent(local, k -> new InsnNode(Opcodes.NOP));
            return new SourceValue(type.getSize(), marker);
        }
    }

    static boolean isStore(int op) { return op >= Opcodes.ISTORE && op <= Opcodes.ASTORE; }
    static boolean isLoad(int op) { return op >= Opcodes.ILOAD && op <= Opcodes.ALOAD; }

    static int split(String owner, MethodNode mn, StringBuilder log) throws AnalyzerException {
        if (mn.instructions.size() == 0) return 0;
        for (AbstractInsnNode in : mn.instructions)
            if (in.getOpcode() == Opcodes.JSR || in.getOpcode() == Opcodes.RET) return 0;  // subroutines: left alone
        Interp interp = new Interp();
        Frame<SourceValue>[] frames = new Analyzer<>(interp).analyze(owner, mn);
        Map<AbstractInsnNode, Web> defs = new IdentityHashMap<>();
        Map<AbstractInsnNode, Web> uses = new IdentityHashMap<>();
        int index = 0;
        for (AbstractInsnNode in : mn.instructions) {
            int op = in.getOpcode();
            if (frames[index] != null) {
                if (isStore(op) || in instanceof IincInsnNode) {
                    Web w = defs.computeIfAbsent(in, k -> new Web());
                    w.slot = var(in); w.first = Math.min(w.first, index);
                    if (op == Opcodes.LSTORE || op == Opcodes.DSTORE) w.size = 2;
                }
            }
            index++;
        }
        for (Map.Entry<Integer, InsnNode> p : interp.params.entrySet()) {
            Web w = new Web(); w.slot = p.getKey(); w.param = true; w.first = -1;
            defs.put(p.getValue(), w);
        }
        // parameter sizes: a long/double parameter occupies two slots
        int slot = (mn.access & Opcodes.ACC_STATIC) != 0 ? 0 : 1;
        for (Type t : Type.getArgumentTypes(mn.desc)) {
            InsnNode marker = interp.params.get(slot);
            if (marker != null) defs.get(marker).size = t.getSize();
            slot += t.getSize();
        }
        index = 0;
        for (AbstractInsnNode in : mn.instructions) {
            int op = in.getOpcode();
            Frame<SourceValue> f = frames[index++];
            if (f == null || !(isLoad(op) || in instanceof IincInsnNode)) continue;
            Web web = null;
            for (AbstractInsnNode d : f.getLocal(var(in)).insns) {
                Web w = defs.get(d);
                if (w == null) return 0;  // a value we cannot attribute: leave the method alone
                if (web == null) web = w.root(); else union(web, w);
                web = web.root();
            }
            if (web == null) return 0;
            if (in instanceof IincInsnNode) union(web, defs.get(in));
            uses.put(in, web);
        }
        // group webs by slot
        Map<Integer, List<Web>> bySlot = new TreeMap<>();
        Set<Web> roots = Collections.newSetFromMap(new IdentityHashMap<>());
        for (Web w : defs.values()) {
            Web r = w.root();
            r.param |= w.param; r.first = Math.min(r.first, w.first); r.size = Math.max(r.size, w.size);
            roots.add(r);
        }
        for (Web r : roots) bySlot.computeIfAbsent(r.slot, k -> new ArrayList<>()).add(r);
        Map<Web, Integer> moved = new IdentityHashMap<>();
        int next = mn.maxLocals;
        for (Map.Entry<Integer, List<Web>> e : bySlot.entrySet()) {
            List<Web> webs = e.getValue();
            if (webs.size() < 2) continue;
            webs.sort(Comparator.comparingInt((Web w) -> w.param ? 0 : 1).thenComparingInt(w -> w.first));
            for (Web w : webs.subList(1, webs.size())) { moved.put(w, next); next += w.size; }
        }
        if (moved.isEmpty()) return 0;
        for (Map.Entry<AbstractInsnNode, Web> e : defs.entrySet()) {
            Integer to = moved.get(e.getValue().root());
            if (to != null && mn.instructions.contains(e.getKey())) setVar(e.getKey(), to);
        }
        for (Map.Entry<AbstractInsnNode, Web> e : uses.entrySet()) {
            Integer to = moved.get(e.getValue().root());
            if (to != null) setVar(e.getKey(), to);
        }
        mn.maxLocals = next;
        mn.localVariables = null;
        mn.attrs = null;  // CLDC StackMap and other unknown attributes name the old slots and offsets
        mn.visibleLocalVariableAnnotations = mn.invisibleLocalVariableAnnotations = null;
        log.append(owner).append('.').append(mn.name).append(mn.desc).append(": ").append(moved.size())
           .append(" web(s) moved off slot(s)");
        TreeSet<Integer> slots = new TreeSet<>();
        for (Web w : moved.keySet()) slots.add(w.slot);
        for (int s : slots) log.append(' ').append(s);
        log.append('\n');
        return moved.size();
    }

    /**
     * An optimizer that folded an always-null field into `aconst_null` leaves calls and field
     * accesses on a null receiver, which decompile to `null.m(...)` and do not compile. A checkcast
     * of null always succeeds, so casting the receiver to the member's owner changes nothing at run
     * time and makes the decompiler print `((Owner) null).m(...)`.
     */
    static int castNullReceivers(String owner, MethodNode mn, StringBuilder log) throws AnalyzerException {
        if (mn.instructions.size() == 0) return 0;
        for (AbstractInsnNode in : mn.instructions)
            if (in.getOpcode() == Opcodes.JSR || in.getOpcode() == Opcodes.RET) return 0;
        Frame<SourceValue>[] frames = new Analyzer<>(new SourceInterpreter()).analyze(owner, mn);
        Map<AbstractInsnNode, String> casts = new IdentityHashMap<>();
        int index = 0;
        for (AbstractInsnNode in : mn.instructions) {
            Frame<SourceValue> f = frames[index++];
            int op = in.getOpcode(), below;
            String target;
            if (f == null) continue;
            if (in instanceof MethodInsnNode && op != Opcodes.INVOKESTATIC) {
                MethodInsnNode m = (MethodInsnNode) in;
                if (m.name.equals("<init>")) continue;
                below = Type.getArgumentTypes(m.desc).length; target = m.owner;
            } else if (op == Opcodes.GETFIELD || op == Opcodes.PUTFIELD) {
                below = op == Opcodes.PUTFIELD ? 1 : 0; target = ((FieldInsnNode) in).owner;
            } else continue;
            if (f.getStackSize() <= below) continue;
            SourceValue receiver = f.getStack(f.getStackSize() - below - 1);
            if (receiver.insns.isEmpty()) continue;
            boolean allNull = true;
            for (AbstractInsnNode src : receiver.insns) allNull &= src.getOpcode() == Opcodes.ACONST_NULL;
            if (!allNull) continue;
            for (AbstractInsnNode src : receiver.insns) {
                String prev = casts.put(src, target);
                if (prev != null && !prev.equals(target)) return 0;  // one null feeding two owners: leave it
            }
        }
        for (Map.Entry<AbstractInsnNode, String> e : casts.entrySet())
            mn.instructions.insert(e.getKey(), new TypeInsnNode(Opcodes.CHECKCAST, e.getValue()));
        if (!casts.isEmpty()) {
            mn.attrs = null;
            log.append(owner).append('.').append(mn.name).append(mn.desc).append(": ").append(casts.size())
               .append(" null receiver(s) cast\n");
        }
        return casts.size();
    }

    /**
     * An optimizer that deleted the stores of unused fields leaves their values (arrays built in
     * <clinit>) on the operand stack at a void `return`. The JVM discards them; the decompiler merges
     * them into one variable of a wrong type. Storing each into a fresh local before the return is
     * the same program and decompiles to one correctly typed variable per value.
     */
    static int storeLeftovers(String owner, MethodNode mn, StringBuilder log) throws AnalyzerException {
        if (mn.instructions.size() == 0) return 0;
        for (AbstractInsnNode in : mn.instructions)
            if (in.getOpcode() == Opcodes.JSR || in.getOpcode() == Opcodes.RET) return 0;
        Frame<BasicValue>[] frames = new Analyzer<>(new BasicInterpreter()).analyze(owner, mn);
        int index = 0, stored = 0, next = mn.maxLocals;
        List<AbstractInsnNode> returns = new ArrayList<>();
        List<Frame<BasicValue>> at = new ArrayList<>();
        for (AbstractInsnNode in : mn.instructions) {
            Frame<BasicValue> f = frames[index++];
            if (f != null && in.getOpcode() == Opcodes.RETURN && f.getStackSize() > 0) { returns.add(in); at.add(f); }
        }
        for (int r = 0; r < returns.size(); r++) {
            Frame<BasicValue> f = at.get(r);
            InsnList stores = new InsnList();
            for (int i = f.getStackSize() - 1; i >= 0; i--) {
                Type t = f.getStack(i).getType();
                if (t == null) return 0;  // an uninitialized value: leave the method alone
                stores.add(new VarInsnNode(t.getOpcode(Opcodes.ISTORE), next));
                next += t.getSize();
                stored++;
            }
            mn.instructions.insertBefore(returns.get(r), stores);
        }
        if (stored > 0) {
            mn.maxLocals = next;
            mn.attrs = null;
            log.append(owner).append('.').append(mn.name).append(mn.desc).append(": ").append(stored)
               .append(" value(s) left on the stack at return stored\n");
        }
        return stored;
    }

    static void union(Web a, Web b) { Web ra = a.root(), rb = b.root(); if (ra != rb) rb.parent = ra; }
    static int var(AbstractInsnNode in) { return in instanceof IincInsnNode ? ((IincInsnNode) in).var : ((VarInsnNode) in).var; }
    static void setVar(AbstractInsnNode in, int v) {
        if (in instanceof IincInsnNode) ((IincInsnNode) in).var = v; else ((VarInsnNode) in).var = v;
    }

    public static void main(String[] args) throws Exception {
        Path in = Paths.get(args[0]), out = Paths.get(args[1]), logPath = Paths.get(args[2]);
        List<String> opts = Arrays.asList(args).subList(3, args.length);
        boolean doSplit = opts.contains("--split");
        Map<String, String> moves = new HashMap<>();
        int mi = opts.indexOf("--map");
        if (mi >= 0) {
            for (String line : Files.readAllLines(Paths.get(opts.get(mi + 1)))) {
                String[] p = line.trim().split("\\s+");
                if (p.length == 2 && !p[0].equals(p[1])) moves.put(p[0], p[1]);
            }
        }
        // --no-split FILE: "class.method(simple,param,types)" per line, methods left unsplit (their split
        // made the decompiler fail; j2pk reference retries with them listed)
        Set<String> unsplit = new HashSet<>();
        int ni = opts.indexOf("--no-split");
        if (ni >= 0) for (String line : Files.readAllLines(Paths.get(opts.get(ni + 1)))) if (!line.trim().isEmpty()) unsplit.add(line.trim());
        Remapper remapper = new SimpleRemapper(moves);
        StringBuilder log = new StringBuilder();
        int methods = 0, webs = 0, nulls = 0;
        List<Path> files = new ArrayList<>();
        try (java.util.stream.Stream<Path> s = Files.walk(in)) { s.filter(p -> p.toString().endsWith(".class")).sorted().forEach(files::add); }
        Map<Path, byte[]> result = new LinkedHashMap<>();
        for (Path p : files) {
            byte[] bytes = Files.readAllBytes(p);
            String name = in.relativize(p).toString().replace('\\', '/').replaceAll("\\.class$", "");
            boolean changed = false;
            ClassNode cn = new ClassNode();
            if (!moves.isEmpty()) {
                new ClassReader(bytes).accept(new ClassRemapper(cn, remapper), 0);
                changed = true;
                if (moves.containsKey(name)) log.append("moved ").append(name).append(" -> ").append(moves.get(name)).append('\n');
            } else {
                new ClassReader(bytes).accept(cn, 0);
            }
            if (doSplit && (cn.version & 0xFFFF) < Opcodes.V1_6) {  // StackMapTable frames would name the old slots
                for (MethodNode mn : cn.methods) {
                    if (storeLeftovers(cn.name, mn, log) > 0) changed = true;
                    int c = castNullReceivers(cn.name, mn, log);
                    if (c > 0) { nulls += c; changed = true; }
                    StringBuilder key = new StringBuilder(cn.name).append('.').append(mn.name).append('(');
                    Type[] params = Type.getArgumentTypes(mn.desc);
                    for (int a = 0; a < params.length; a++) {
                        String t = params[a].getClassName();
                        key.append(a > 0 ? "," : "").append(t.substring(t.lastIndexOf('.') + 1));
                    }
                    if (unsplit.contains(key.append(')').toString())) { log.append(key).append(": left unsplit\n"); continue; }
                    int n = split(cn.name, mn, log);
                    if (n > 0) { methods++; webs += n; changed = true; }
                }
            }
            if (changed) {
                if (!moves.isEmpty()) for (MethodNode mn : cn.methods) mn.attrs = null;  // StackMap names old classes
                ClassWriter cw = new ClassWriter(0);
                cn.accept(cw);
                bytes = cw.toByteArray();
            }
            result.put(out.resolve(cn.name + ".class"), bytes);
        }
        if (in.equals(out)) for (Path p : files) Files.delete(p);
        for (Map.Entry<Path, byte[]> e : result.entrySet()) {
            Files.createDirectories(e.getKey().getParent());
            Files.write(e.getKey(), e.getValue());
        }
        Files.write(logPath, log.toString().getBytes("UTF-8"));
        StringBuilder say = new StringBuilder("prepare classes:");
        if (!moves.isEmpty()) say.append(' ').append(moves.size()).append(" class(es) moved to one package;");
        if (doSplit) say.append(' ').append(webs).append(" web(s) split in ").append(methods).append(" method(s), ")
                        .append(nulls).append(" null receiver(s) cast");
        System.out.println(say);
    }
}
