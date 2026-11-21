import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.stream.Stream;

import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.tree.AbstractInsnNode;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.InsnList;
import org.objectweb.asm.tree.JumpInsnNode;
import org.objectweb.asm.tree.LabelNode;
import org.objectweb.asm.tree.LookupSwitchInsnNode;
import org.objectweb.asm.tree.MethodInsnNode;
import org.objectweb.asm.tree.MethodNode;
import org.objectweb.asm.tree.TableSwitchInsnNode;

/**
 * j2pk oracle: gives every busy wait in the original class files a Thread.yield per iteration, as
 * J2Cpp does in the translation (J2Cpp.spinWait). A busy wait is a backward conditional jump over
 * code that only reads: constants, loads, field and array reads, arithmetic, comparisons, jumps
 * inside it (`77: aload_0; getfield ar; iconst_0; aaload; ifnonnull 77`). On the phone another thread
 * (paint, a timer) ends it; under the oracle's scheduler nothing else runs while it spins. The jump is
 * sent through `yield; goto loop` appended to the method, so the first test does not yield and a
 * run that ends behaves exactly as before.
 *
 *   java -cp asm.jar:asm-tree.jar:. SpinYield CLASSES_DIR YIELD_OWNER
 *
 * YIELD_OWNER is the class whose static yield()V is called (oracle/OracleThread after the oracle's
 * Thread rewrite). Prints one line per loop changed.
 *
 * It also sends Class.getResourceAsStream through oracle/OracleSyst.resource (see resources()).
 */
public final class SpinYield {
    public static void main(String[] args) throws IOException {
        Path dir = Paths.get(args[0]);
        String owner = args[1];
        List<Path> files = new ArrayList<>();
        try (Stream<Path> s = Files.walk(dir)) {
            s.filter(p -> p.toString().endsWith(".class")).forEach(files::add);
        }
        for (Path f : files) {
            ClassNode cn = new ClassNode();
            new ClassReader(Files.readAllBytes(f)).accept(cn, 0);
            int changed = 0;
            for (MethodNode m : cn.methods) changed += patch(cn.name, m, owner);
            for (MethodNode m : cn.methods) changed += resources(m);
            if (changed == 0) continue;
            // No stack map frame for the appended block: the oracle and bisect load these classes
            // from the boot class path, which the JVM does not verify (j2pk bisect's javac output is
            // version 52; J2ME class files are older and have no StackMapTable).
            ClassWriter cw = new ClassWriter(ClassWriter.COMPUTE_MAXS);
            cn.accept(cw);
            Files.write(f, cw.toByteArray());
        }
    }

    /**
     * Class.getResourceAsStream(String) becomes oracle/OracleSyst.resource(Class, String): the same
     * stack, and resources in folders are found (the oracle's java.base resources are only the root
     * files). Not listed in the output: it does not change what the game does.
     */
    static int resources(MethodNode m) {
        int n = 0;
        for (AbstractInsnNode i = m.instructions.getFirst(), next; i != null; i = next) {
            next = i.getNext();
            if (!(i instanceof MethodInsnNode)) continue;
            MethodInsnNode call = (MethodInsnNode) i;
            if (call.getOpcode() == Opcodes.INVOKEVIRTUAL && call.owner.equals("java/lang/Class")
                    && call.name.equals("getResourceAsStream") && call.desc.equals("(Ljava/lang/String;)Ljava/io/InputStream;")) {
                m.instructions.set(call, new MethodInsnNode(Opcodes.INVOKESTATIC, "oracle/OracleSyst", "resource",
                    "(Ljava/lang/Class;Ljava/lang/String;)Ljava/io/InputStream;", false));
                n++;
            }
        }
        return n;
    }

    static int patch(String cls, MethodNode m, String owner) {
        InsnList code = m.instructions;
        if (code.size() == 0) return 0;
        Map<LabelNode, Integer> at = new HashMap<>();
        AbstractInsnNode[] insns = code.toArray();
        for (int i = 0; i < insns.length; i++) if (insns[i] instanceof LabelNode) at.put((LabelNode) insns[i], i);
        List<JumpInsnNode> spins = new ArrayList<>();
        for (int i = 0; i < insns.length; i++) {
            if (!(insns[i] instanceof JumpInsnNode)) continue;
            JumpInsnNode j = (JumpInsnNode) insns[i];
            int op = j.getOpcode();
            if (op == Opcodes.GOTO || op == Opcodes.JSR) continue;
            int start = at.get(j.label);
            if (start >= i || !readsOnly(insns, at, start, i)) continue;
            spins.add(j);
        }
        for (JumpInsnNode j : spins) {
            LabelNode loop = j.label, wait = new LabelNode();
            code.add(wait);
            code.add(new MethodInsnNode(Opcodes.INVOKESTATIC, owner, "yield", "()V", false));
            code.add(new JumpInsnNode(Opcodes.GOTO, loop));
            j.label = wait;
            System.out.println(cls + "." + m.name + m.desc + ": busy wait at instruction " + at.get(loop) + " yields");
        }
        return spins.size();
    }

    /** Instructions start..end only read, and their jumps stay inside start..end+1. */
    static boolean readsOnly(AbstractInsnNode[] insns, Map<LabelNode, Integer> at, int start, int end) {
        for (int k = start; k <= end; k++) {
            AbstractInsnNode n = insns[k];
            int op = n.getOpcode();
            if (op < 0) continue;  // label, line number, frame
            if (n instanceof TableSwitchInsnNode || n instanceof LookupSwitchInsnNode) return false;
            if (n instanceof JumpInsnNode) {
                if (op == Opcodes.JSR) return false;
                int t = at.get(((JumpInsnNode) n).label);
                if (t < start || t > end + 1) {
                    // a jump to the first instruction after the loop is its exit too
                    boolean exit = true;
                    for (int x = end + 1; x < t && x < insns.length; x++) if (insns[x].getOpcode() >= 0) exit = false;
                    if (!exit) return false;
                }
                continue;
            }
            boolean read = op <= Opcodes.SALOAD                                // constants, ldc, loads, array loads
                    || (op >= Opcodes.POP && op <= Opcodes.LXOR)               // stack ops, arithmetic
                    || (op >= Opcodes.I2L && op <= Opcodes.DCMPG)              // conversions, comparisons
                    || op == Opcodes.GETSTATIC || op == Opcodes.GETFIELD
                    || op == Opcodes.ARRAYLENGTH || op == Opcodes.CHECKCAST || op == Opcodes.INSTANCEOF;
            if (!read) return false;
        }
        return true;
    }
}
