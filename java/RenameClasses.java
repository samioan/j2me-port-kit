import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.stream.Stream;
import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassVisitor;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.FieldVisitor;
import org.objectweb.asm.MethodVisitor;
import org.objectweb.asm.Opcodes;
import org.objectweb.asm.commons.ClassRemapper;
import org.objectweb.asm.commons.Remapper;

/**
 * Applies a rename map (the game's names.map plus the automatic renames, j2pk reference) to class
 * files, for decompilers without a renaming plugin (Sporeflower). The same names as
 * ChRenamer.java gives Vineflower: the same map keys, and members named after Java keywords
 * become {@code <name>_}. A member reached through a subclass is renamed where it is declared.
 *
 * Usage: RenameClasses MAP IN_DIR OUT_DIR
 */
public class RenameClasses {
    static final Set<String> KEYWORDS = Set.of(
        "abstract", "assert", "boolean", "break", "byte", "case", "catch", "char", "class", "const",
        "continue", "default", "do", "double", "else", "enum", "extends", "final", "finally", "float",
        "for", "goto", "if", "implements", "import", "instanceof", "int", "interface", "long", "native",
        "new", "package", "private", "protected", "public", "return", "short", "static", "strictfp",
        "super", "switch", "synchronized", "this", "throw", "throws", "transient", "try", "void",
        "volatile", "while", "true", "false", "null");

    final Map<String, String> classes = new HashMap<>(), fields = new HashMap<>(), methods = new HashMap<>();
    final Map<String, String> superOf = new HashMap<>();
    final Map<String, String[]> interfacesOf = new HashMap<>();
    final Map<String, Set<String>> fieldsOf = new HashMap<>(), methodsOf = new HashMap<>();

    static String simple(String internal) {
        return internal.substring(internal.lastIndexOf('/') + 1);
    }

    /** The class in the game that declares owner's member (key "name:desc" or "name desc"), or null. */
    String declaring(String owner, String key, Map<String, Set<String>> members) {
        List<String> queue = new ArrayList<>(List.of(owner));
        Set<String> seen = new HashSet<>();
        while (!queue.isEmpty()) {
            String c = queue.remove(0);
            if (c == null || !seen.add(c) || !members.containsKey(c)) continue;
            if (members.get(c).contains(key)) return c;
            queue.add(superOf.get(c));
            for (String i : interfacesOf.getOrDefault(c, new String[0])) queue.add(i);
        }
        return null;
    }

    String params(String desc, boolean renamedTypes) {
        StringBuilder out = new StringBuilder("(");
        int i = 1;
        boolean first = true;
        while (desc.charAt(i) != ')') {
            int dims = 0;
            while (desc.charAt(i) == '[') { dims++; i++; }
            String t;
            char ch = desc.charAt(i);
            if (ch == 'L') {
                int end = desc.indexOf(';', i);
                String full = desc.substring(i + 1, end);
                t = simple(full);
                if (renamedTypes && classes.containsKey(t)) t = classes.get(t);
                i = end + 1;
            } else {
                t = switch (ch) {
                    case 'I' -> "int"; case 'Z' -> "boolean"; case 'B' -> "byte"; case 'C' -> "char";
                    case 'S' -> "short"; case 'J' -> "long"; case 'F' -> "float"; case 'D' -> "double";
                    default -> throw new IllegalArgumentException(desc);
                };
                i++;
            }
            if (!first) out.append(',');
            first = false;
            out.append(t);
            for (int d = 0; d < dims; d++) out.append("[]");
        }
        return out.append(')').toString();
    }

    final Remapper remapper = new Remapper() {
        @Override
        public String map(String internalName) {
            if (!superOf.containsKey(internalName)) return internalName;
            String n = classes.get(simple(internalName));
            if (n == null) return internalName;
            int slash = internalName.lastIndexOf('/');
            return slash < 0 ? n : internalName.substring(0, slash + 1) + n;
        }

        @Override
        public String mapFieldName(String owner, String name, String desc) {
            String decl = declaring(owner, name + ":" + desc, fieldsOf);
            if (decl == null) return name;
            String k = simple(decl) + "." + name;
            String n = fields.get(k + ":" + desc);
            if (n == null) n = fields.get(k);
            if (n == null && KEYWORDS.contains(name)) n = name + "_";
            return n != null ? n : name;
        }

        @Override
        public String mapMethodName(String owner, String name, String desc) {
            if (name.startsWith("<")) return name;
            String decl = declaring(owner, name + " " + desc, methodsOf);
            if (decl == null) return name;
            String k = simple(decl) + "." + name;
            String n = methods.get(k + desc);
            if (n == null) n = methods.get(k + params(desc, false));
            if (n == null) n = methods.get(k + params(desc, true));
            if (n == null && KEYWORDS.contains(name)) n = name + "_";
            return n != null ? n : name;
        }
    };

    public static void main(String[] args) throws IOException {
        RenameClasses r = new RenameClasses();
        for (String raw : Files.readAllLines(Paths.get(args[0]), StandardCharsets.UTF_8)) {
            String line = raw.strip();
            if (line.isEmpty() || line.startsWith("#")) continue;
            String[] p = line.split("\\s+");
            if (p.length < 3) throw new IllegalStateException("bad map line: " + raw);
            switch (p[0]) {
                case "class" -> r.classes.put(p[1], p[2]);
                case "field" -> r.fields.put(p[1], p[2]);
                case "method" -> r.methods.put(p[1], p[2]);
                default -> throw new IllegalStateException("bad map line: " + raw);
            }
        }
        Path in = Paths.get(args[1]), out = Paths.get(args[2]);
        Map<String, byte[]> bytes = new HashMap<>();
        List<Path> files;
        try (Stream<Path> walk = Files.walk(in)) {
            files = walk.filter(p -> p.toString().endsWith(".class")).toList();
        }
        for (Path f : files) {
            byte[] b = Files.readAllBytes(f);
            ClassReader cr = new ClassReader(b);
            String name = cr.getClassName();
            bytes.put(name, b);
            r.superOf.put(name, cr.getSuperName());
            r.interfacesOf.put(name, cr.getInterfaces());
            Set<String> fs = new HashSet<>(), ms = new HashSet<>();
            cr.accept(new ClassVisitor(Opcodes.ASM9) {
                @Override
                public FieldVisitor visitField(int access, String n, String d, String s, Object v) { fs.add(n + ":" + d); return null; }
                @Override
                public MethodVisitor visitMethod(int access, String n, String d, String s, String[] e) { ms.add(n + " " + d); return null; }
            }, ClassReader.SKIP_CODE);
            r.fieldsOf.put(name, fs);
            r.methodsOf.put(name, ms);
        }
        for (Map.Entry<String, byte[]> e : bytes.entrySet()) {
            ClassReader cr = new ClassReader(e.getValue());
            ClassWriter cw = new ClassWriter(0);
            cr.accept(new ClassRemapper(cw, r.remapper), 0);
            Path dest = out.resolve(r.remapper.map(e.getKey()) + ".class");
            Files.createDirectories(dest.getParent());
            Files.write(dest, cw.toByteArray());
        }
        System.out.println("renamed " + bytes.size() + " classes");
    }
}
