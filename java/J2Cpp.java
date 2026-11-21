import com.sun.tools.javac.api.JavacTaskImpl;
import com.sun.tools.javac.api.JavacTool;
import com.sun.tools.javac.code.Flags;
import com.sun.tools.javac.code.Kinds;
import com.sun.tools.javac.code.Symbol;
import com.sun.tools.javac.code.Symbol.ClassSymbol;
import com.sun.tools.javac.code.Symbol.MethodSymbol;
import com.sun.tools.javac.code.Symbol.VarSymbol;
import com.sun.tools.javac.code.Type;
import com.sun.tools.javac.code.TypeTag;
import com.sun.tools.javac.tree.JCTree;
import com.sun.tools.javac.tree.JCTree.*;
import com.sun.tools.javac.tree.TreeInfo;
import com.sun.tools.javac.tree.TreeScanner;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.*;
import javax.tools.JavaFileObject;
import javax.tools.StandardJavaFileManager;

/**
 * Java -> C++17 translator for the reference sources (adapted from soul-of-darkness-remastered).
 *
 * It walks javac's attributed syntax trees, so every expression's static type and every
 * identifier's symbol come from the Java compiler itself rather than from guesses.
 * Java semantics that differ from C++ are made explicit in the output:
 *   - left-to-right operand/argument evaluation (sequenced lambdas where order is observable)
 *   - compound assignment reading its target before evaluating the right-hand side
 *   - masked shift counts, >>> , division by zero / INT_MIN, array bounds and null checks
 *   - labeled break/continue, switch-scoped locals, static initialization order
 *
 * usage: J2Cpp <classpath> <outDir> <emitClass,emitClass,...> <file.java>...
 */
public final class J2Cpp {
    static final Set<String> CPP_RESERVED = new HashSet<>(Arrays.asList(
        "and", "or", "xor", "not", "bitand", "bitor", "compl", "and_eq", "or_eq", "xor_eq", "not_eq",
        "auto", "delete", "friend", "namespace", "operator", "template", "typename", "using", "virtual",
        "inline", "struct", "typedef", "bool", "asm", "union", "register", "signed", "unsigned", "extern",
        "explicit", "export", "mutable", "sizeof", "typeid", "wchar_t", "near", "far", "small",
        "errno", "stdin", "stdout", "stderr", "NULL", "EOF", "TRUE", "FALSE", "IN", "OUT", "interface",
        "constexpr", "decltype", "noexcept", "nullptr", "alignas", "alignof", "concept", "requires",
        "int8_t", "int16_t", "int32_t", "int64_t", "main", "environ", "cdecl", "pascal", "huge"));

    final Set<String> emit = new LinkedHashSet<>();
    // port.json lazy_init (-Dj2cpp.lazy): classes initialized on entering a constructor or static
    // method, not by portClinitAll (their static initializer reads state the game sets up later)
    static final Set<String> LAZY = new HashSet<>();
    static {
        for (String n : System.getProperty("j2cpp.lazy", "").split(",")) if (!n.trim().isEmpty()) LAZY.add(n.trim());
    }
    // Class -> its fields in class-file order (-Dj2cpp.fieldOrder, j2pk translate): the order of the
    // state capture, the order EngineOracle fingerprints them in, whatever order the source declares.
    static final Map<String, List<String>> FIELD_ORDER = new HashMap<>();
    static {
        String path = System.getProperty("j2cpp.fieldOrder");
        if (path != null) {
            try {
                for (String line : Files.readAllLines(Paths.get(path), StandardCharsets.UTF_8)) {
                    String[] p = line.trim().split("\\s+");
                    if (p.length > 0 && !p[0].isEmpty()) FIELD_ORDER.put(p[0], Arrays.asList(p).subList(1, p.length));
                }
            } catch (java.io.IOException e) {
                throw new IllegalStateException(e);
            }
        }
    }

    /** The class's field declarations in class-file order (source order when the order is not known). */
    static List<JCVariableDecl> fieldsInOrder(JCClassDecl c) {
        List<JCVariableDecl> out = new ArrayList<>();
        for (JCTree d : c.defs) if (d instanceof JCVariableDecl) out.add((JCVariableDecl) d);
        List<String> order = FIELD_ORDER.get(c.name.toString());
        if (order != null) {
            out.sort(Comparator.comparingInt(v -> {
                int i = order.indexOf(v.name.toString());
                return i < 0 ? Integer.MAX_VALUE : i;
            }));
        }
        return out;
    }
    final Map<MethodSymbol, String> methodNames = new HashMap<>();
    final StringBuilder out = new StringBuilder();
    int indent = 0;
    int tmpCounter = 0;
    ClassSymbol currentClass;

    public static void main(String[] args) throws Exception {
        String classpath = args[0];
        Path outDir = Paths.get(args[1]);
        J2Cpp j = new J2Cpp();
        j.emit.addAll(Arrays.asList(args[2].split(",")));
        List<File> files = new ArrayList<>();
        for (int i = 3; i < args.length; i++) files.add(new File(args[i]));
        JavacTool tool = JavacTool.create();
        StandardJavaFileManager fm = tool.getStandardFileManager(null, null, StandardCharsets.UTF_8);
        Iterable<? extends JavaFileObject> units = fm.getJavaFileObjectsFromFiles(files);
        List<String> options = Arrays.asList("-proc:none", "-nowarn", "-encoding", "UTF-8", "--release", "8", "-cp", classpath);
        JavacTaskImpl task = (JavacTaskImpl) tool.getTask(null, fm, null, options, null, units);
        List<JCCompilationUnit> cus = new ArrayList<>();
        for (Object cu : task.parse()) cus.add((JCCompilationUnit) cu);
        task.analyze();
        List<JCClassDecl> classes = new ArrayList<>();
        for (JCCompilationUnit cu : cus)
            for (JCTree def : cu.defs) {
                if (def instanceof JCClassDecl && j.emit.contains(((JCClassDecl) def).name.toString()))
                    classes.add((JCClassDecl) def);
                if (def instanceof JCImport) IMPORTS.add(((JCImport) def).qualid.toString());
            }
        if (classes.size() != j.emit.size()) throw new IllegalStateException("missing classes to emit");
        classes.sort(Comparator.comparingInt(c -> new ArrayList<>(j.emit).indexOf(c.name.toString())));
        j.hostInterfaces(classes);
        // bases before derived classes (the header defines structs in this order)
        List<JCClassDecl> ordered = new ArrayList<>();
        while (ordered.size() < classes.size())
            for (JCClassDecl c : classes) {
                if (ordered.contains(c)) continue;
                Type s = j.cppBase(c.sym);
                boolean ready = s == null || !j.generated(s.tsym) || ordered.stream().anyMatch(o -> o.sym == s.tsym);
                if (ready) ordered.add(c);
            }
        classes = ordered;
        for (JCClassDecl c : classes) j.indexBodies(c);
        j.findTwoPhase(classes);
        for (JCClassDecl c : classes) j.assignMethodNames(c, classes);
        CLASS_NAMES.addAll(j.emit);
        for (JCClassDecl c : classes) {
            Set<String> own = new HashSet<>();
            for (JCTree d : c.defs) if (d instanceof JCVariableDecl) own.add(((JCVariableDecl) d).name.toString());
            for (String f : own) if (own.contains(f + "_")) CLASHING.add(f);
        }
        Files.createDirectories(outDir);
        Files.write(outDir.resolve("game_gen.h"), j.header(classes).getBytes(StandardCharsets.UTF_8));
        for (JCClassDecl c : classes)
            Files.write(outDir.resolve(c.name + ".cpp"), j.source(c).getBytes(StandardCharsets.UTF_8));
        System.out.println("j2cpp: wrote " + classes.size() + " classes -> " + outDir);
    }

    // ---------------------------------------------------------------- names and types

    static final Set<String> CLASS_NAMES = new HashSet<>();
    /** The import declarations of the translated sources; OPTIONAL_APIS: package prefix, runtime header. */
    static final Set<String> IMPORTS = new HashSet<>();
    static final String[][] OPTIONAL_APIS = {{"com.mascotcapsule.micro3d.v3.", "micro3d.h"}, {"javax.microedition.m3g.", "m3g.h"}};
    /** Field names N that a class declares beside a field N_: where N needs mangling (a C++ word or a
     *  class name) it becomes N_x, not N_ (a field d beside a class d and a field d_ in one class). */
    static final Set<String> CLASHING = new HashSet<>();

    static String safe(String n) {
        if (!CPP_RESERVED.contains(n) && !CLASS_NAMES.contains(n)) return n;
        return CLASHING.contains(n) ? n + "_x" : n + "_";
    }

    static String sigCode(Type t) {
        switch (t.getTag()) {
            case INT: return "I";
            case BOOLEAN: return "Z";
            case BYTE: return "B";
            case SHORT: return "S";
            case CHAR: return "C";
            case LONG: return "J";
            case ARRAY: return "A" + sigCode(((Type.ArrayType) t).elemtype);
            default: return t.tsym.name.toString();
        }
    }

    /**
     * C++ names for a class's methods. Java resolves overloads and overrides by signature, C++ by name
     * (a derived declaration hides every base overload of that name), so a name is mangled with its
     * signature whenever it is overloaded or collides with a field anywhere in the class's family
     * (all emitted classes related by inheritance). Overrides therefore keep one name across the family.
     * A static method with the same name and signature as an instance method in the family (legal
     * in bytecode, which obfuscators produce) gets its own "s_" name: MSVC lets a static hide an
     * inherited virtual, GCC and Clang (the Android NDK) reject it.
     */
    void assignMethodNames(JCClassDecl c, List<JCClassDecl> all) {
        Set<ClassSymbol> family = family(c.sym, all);
        Map<String, Set<String>> sigs = new HashMap<>();
        Set<String> instanceSigs = new HashSet<>();
        Set<String> fields = new HashSet<>();
        for (JCClassDecl k : all) {
            if (!family.contains(k.sym)) continue;
            for (JCTree d : k.defs) {
                if (d instanceof JCMethodDecl) {
                    JCMethodDecl m = (JCMethodDecl) d;
                    sigs.computeIfAbsent(m.name.toString(), x -> new HashSet<>()).add(sig(m));
                    if (!m.sym.isStatic()) instanceSigs.add(m.name + "/" + sig(m));
                }
                if (d instanceof JCVariableDecl) fields.add(((JCVariableDecl) d).name.toString());
            }
        }
        for (JCTree d : c.defs) {
            if (!(d instanceof JCMethodDecl)) continue;
            JCMethodDecl m = (JCMethodDecl) d;
            String n = m.name.toString();
            if (n.equals("<init>")) continue;
            String name = safe(n);
            // an override of a library class's method (InputStream.read(), read(byte[], int, int)) keeps
            // its name: the runtime's virtual is called by that name, and C++ overloading tells the
            // overloads apart
            boolean libraryOverride = !m.sym.isStatic() && overridesLibrary(c.sym, m.sym);
            if (!libraryOverride && (sigs.get(n).size() > 1 || fields.contains(n) || emit.contains(n))) name = "m_" + n + "_" + sig(m);
            if (m.sym.isStatic() && instanceSigs.contains(n + "/" + sig(m))) name = "s_" + n + "_" + sig(m);
            methodNames.put(m.sym, name);
        }
    }

    /** Whether m overrides (same name and parameter types) a method of a library class above c. */
    boolean overridesLibrary(ClassSymbol c, MethodSymbol m) {
        for (Type t = c.getSuperclass(); t != null && t.tsym instanceof ClassSymbol; t = ((ClassSymbol) t.tsym).getSuperclass()) {
            ClassSymbol k = (ClassSymbol) t.tsym;
            if (generated(k)) continue;
            for (Symbol s : k.members().getSymbolsByName(m.name)) {
                if (!(s instanceof MethodSymbol) || s.isStatic()) continue;
                if (s.type.getParameterTypes().toString().equals(m.type.getParameterTypes().toString())) return true;
            }
        }
        return false;
    }

    static String sig(JCMethodDecl m) {
        StringBuilder sb = new StringBuilder();
        for (JCVariableDecl p : m.params) sb.append(sigCode(p.sym.type));
        if (m.params.isEmpty()) sb.append("V");
        return sb.toString();
    }

    /** The emitted classes connected to c through extends (ancestors, descendants and their relatives). */
    Set<ClassSymbol> family(ClassSymbol c, List<JCClassDecl> all) {
        Set<ClassSymbol> out = new HashSet<>();
        Deque<ClassSymbol> work = new ArrayDeque<>();
        work.add(c);
        while (!work.isEmpty()) {
            ClassSymbol k = work.pop();
            if (!out.add(k)) continue;
            Type sup = cppBase(k);
            if (sup != null && sup.tsym instanceof ClassSymbol && generated(sup.tsym)) work.add((ClassSymbol) sup.tsym);
            for (JCClassDecl o : all) {
                Type s = cppBase(o.sym);
                if (s != null && s.tsym == k) work.add(o.sym);
            }
        }
        return out;
    }

    /** A constructor of a two-phase class (findTwoPhase): ctor_N runs super/this, the instance
     *  initializers and the body on the fully built object; new_N allocates and runs it. */
    void twoPhaseCtor(JCClassDecl c, JCMethodDecl m, List<JCVariableDecl> instanceInits) {
        String name = ctorNames.get(m.sym);
        line("void " + c.name + "::" + name + "(" + params(m) + ") {");
        indent++;
        boolean delegates = false, chained = false;
        for (JCStatement s : m.body.stats) {
            if (!isSuperOrThisCall(s)) continue;
            JCMethodInvocation call = (JCMethodInvocation) ((JCExpressionStatement) s).expr;
            chained = true;
            Symbol target = TreeInfo.symbol(call.meth);
            List<String> as = new ArrayList<>();
            for (JCExpression a : call.args) as.add(expr(a));
            if (TreeInfo.name(call.meth).contentEquals("this")) {
                delegates = true;
                line("this->" + c.name + "::" + ctorNames.get(target) + "(" + String.join(", ", as) + ");");
            } else if (ctorNames.containsKey(target)) {
                line("this->" + className(target.owner) + "::" + ctorNames.get(target) + "(" + String.join(", ", as) + ");");
            }
        }
        if (!chained) {
            Type sup = c.sym.getSuperclass();
            String n = sup != null && generated(sup.tsym) ? noArgCtor(sup.tsym) : null;
            if (n != null) line("this->" + className(sup.tsym) + "::" + n + "();");
        }
        if (LAZY.contains(c.name.toString())) line(c.name + "::clinit();");
        if (!delegates) for (JCVariableDecl v : instanceInits) line("this->" + safe(v.name.toString()) + " = " + initExpr(v.init, v.sym.type) + ";");
        for (JCStatement s : m.body.stats) if (!isSuperOrThisCall(s)) stmt(s);
        indent--;
        line("}");
        line("");
        if ((c.sym.flags() & Flags.ABSTRACT) == 0) {
            List<String> ps = new ArrayList<>();
            for (JCVariableDecl p : m.params) ps.add(safe(p.name.toString()));
            line("Ref<" + c.name + "> " + c.name + "::new" + name.substring(4) + "(" + params(m) + ") {");
            indent++;
            line("Ref<" + c.name + "> self = jnew<" + c.name + ">();");
            line("self->" + name + "(" + String.join(", ", ps) + ");");
            line("return self;");
            indent--;
            line("}");
            line("");
        }
    }

    /** Game interfaces placed in the class tree (hostInterfaces): interface -> its implementers' common
     *  superclass, which becomes the interface's C++ base. */
    final Map<Symbol, Type> hosts = new HashMap<>();

    /** A game interface I (extending no interface) whose direct implementers all have the same
     *  superclass S and implement no other game interface sits between them in C++: struct I : S, and
     *  each implementer derives from I (Galaxy on Fire: bb, br, cm extend aq and implement cq; o, bw
     *  extend Object and implement db). Java's casts, instanceof and interface calls then work through
     *  dynamic_cast and virtual calls. */
    void hostInterfaces(List<JCClassDecl> classes) {
        Map<Symbol, List<ClassSymbol>> impls = new LinkedHashMap<>();
        for (JCClassDecl c : classes)
            for (Type i : c.sym.getInterfaces())
                if (generated(i.tsym)) impls.computeIfAbsent(i.tsym, k -> new ArrayList<>()).add(c.sym);
        next:
        for (Map.Entry<Symbol, List<ClassSymbol>> e : impls.entrySet()) {
            if (!((ClassSymbol) e.getKey()).getInterfaces().isEmpty()) continue;
            Type host = null;
            for (ClassSymbol k : e.getValue()) {
                if ((k.flags() & Flags.INTERFACE) != 0) continue next;
                for (Type i : k.getInterfaces()) if (generated(i.tsym) && i.tsym != e.getKey()) continue next;
                Type s = k.getSuperclass();
                if (host == null) host = s;
                else if (host.tsym != s.tsym) continue next;
            }
            if (host != null) hosts.put(e.getKey(), host);
        }
    }

    /** The C++ base of c: its superclass, except around a game interface placed in the class tree
     *  (hostInterfaces): the interface's base is its implementers' superclass and they derive from
     *  it. Other uses of a game interface are not supported. */
    Type cppBase(ClassSymbol c) {
        Type sup = c.getSuperclass();
        if ((c.flags() & Flags.INTERFACE) != 0) return hosts.getOrDefault(c, sup);
        for (Type i : c.getInterfaces()) if (hosts.containsKey(i.tsym)) return i;
        // an interface with implementers of different superclasses: those extending Object derive from it
        boolean plain = sup == null || sup.getTag() != TypeTag.CLASS || sup.tsym.getQualifiedName().contentEquals("java.lang.Object");
        if (plain && c.getInterfaces().size() == 1) {
            Type i = c.getInterfaces().head;
            if (generated(i.tsym) && ((ClassSymbol) i.tsym).getInterfaces().isEmpty()) return i;
        }
        return sup;
    }

    /** Classes built in two phases (findTwoPhase) and their constructors' names (ctor_0, ctor_1, ...). */
    final Set<Symbol> twoPhase = new HashSet<>();
    final Map<Symbol, String> ctorNames = new HashMap<>();

    /** Java dispatches a virtual call in a constructor to the subclass's override, and a subclass field
     *  the override sets keeps its value; a C++ constructor calls the base's version and then resets
     *  the subclass's members. A class family where a constructor calls (directly or through methods
     *  of this) a method some subclass overrides is built in two phases instead: the C++ constructor
     *  only zeroes the fields, each Java constructor becomes ctor_N(...) and `new X(...)` becomes
     *  X::new_N(...), which allocates and then runs ctor_N (Galaxy on Fire: ah's constructor calls
     *  e(), which bp overrides to create its Camera). */
    void findTwoPhase(List<JCClassDecl> classes) {
        Map<Symbol, JCClassDecl> decls = new HashMap<>();
        for (JCClassDecl c : classes) decls.put(c.sym, c);
        for (JCClassDecl c : classes) {
            if (twoPhase.contains(c.sym)) continue;
            String culprit = null;
            for (JCTree d : c.defs)
                if (d instanceof JCMethodDecl && ((JCMethodDecl) d).name.contentEquals("<init>") && ((JCMethodDecl) d).body != null) {
                    culprit = virtualCallOnThis(((JCMethodDecl) d).body, c.sym, classes, new HashSet<>());
                    if (culprit != null) break;
                }
            if (culprit == null) continue;
            Set<ClassSymbol> fam = family(c.sym, classes);
            boolean ok = true;
            for (ClassSymbol k : fam)
                for (Type s = k.getSuperclass(); s != null && s.getTag() == TypeTag.CLASS; s = ((ClassSymbol) s.tsym).getSuperclass())
                    if (!generated(s.tsym) && !s.tsym.getQualifiedName().contentEquals("java.lang.Object")) ok = false;
            if (!ok) {
                System.err.println("j2cpp: warning: " + c.name + "'s constructor calls " + culprit
                                   + ", overridden in a subclass, but its family extends a library class; the base version runs");
                continue;
            }
            twoPhase.addAll(fam);
        }
        for (Symbol k : twoPhase) {
            JCClassDecl c = decls.get(k);
            if (c == null) continue;
            int i = 0;
            for (JCTree d : c.defs)
                if (d instanceof JCMethodDecl && ((JCMethodDecl) d).name.contentEquals("<init>")) ctorNames.put(((JCMethodDecl) d).sym, "ctor_" + i++);
        }
    }

    /** The first call in `tree` (following calls on this into the class's own methods) to a method of
     *  this that an emitted subclass of `self` overrides, or null. */
    String virtualCallOnThis(JCTree tree, ClassSymbol self, List<JCClassDecl> classes, Set<Symbol> seen) {
        String[] found = {null};
        new TreeScanner() {
            @Override public void visitApply(JCMethodInvocation inv) {
                super.visitApply(inv);
                if (found[0] != null) return;
                boolean onThis = inv.meth instanceof JCIdent
                    || (inv.meth instanceof JCFieldAccess && ((JCFieldAccess) inv.meth).selected instanceof JCIdent
                        && ((JCIdent) ((JCFieldAccess) inv.meth).selected).name.contentEquals("this"));
                Symbol s = TreeInfo.symbol(inv.meth);
                if (!onThis || !(s instanceof MethodSymbol) || s.isStatic() || s.name.contentEquals("<init>")) return;
                if ((s.flags() & (Flags.PRIVATE | Flags.FINAL)) == 0 && bodies.containsKey(s)) {
                    String sg = sig(bodies.get(s));
                    for (JCClassDecl k : classes) {
                        if (k.sym == s.owner || !extendsClass(k.sym, s.owner) || !extendsClass(k.sym, self)) continue;
                        for (JCTree d : k.defs)
                            if (d instanceof JCMethodDecl && ((JCMethodDecl) d).name.contentEquals(s.name) && sig((JCMethodDecl) d).equals(sg)) {
                                found[0] = s.owner.name + "." + s.name;
                                return;
                            }
                    }
                }
                if (bodies.containsKey(s) && seen.add(s)) {
                    String deeper = virtualCallOnThis(bodies.get(s).body, self, classes, seen);
                    if (deeper != null) found[0] = deeper;
                }
            }
        }.scan(tree);
        return found[0];
    }

    /** The constructor ctor_N a two-phase class's constructor calls for super() without arguments. */
    String noArgCtor(Symbol cls) {
        for (Map.Entry<Symbol, String> e : ctorNames.entrySet())
            if (e.getKey().owner == cls && ((MethodSymbol) e.getKey()).params().isEmpty()) return e.getValue();
        return null;
    }

    /** Whether k is a, or extends a, by superclasses. */
    static boolean extendsClass(ClassSymbol k, Symbol a) {
        for (Type s = k.type; s != null && s.getTag() == TypeTag.CLASS; s = ((ClassSymbol) s.tsym).getSuperclass())
            if (s.tsym == a) return true;
        return false;
    }

    /** A game interface placed in the class tree on a class other than Object (hostInterfaces). */
    boolean hosted(Symbol c) {
        Type h = hosts.get(c);
        return h != null && h.getTag() == TypeTag.CLASS && !h.tsym.getQualifiedName().contentEquals("java.lang.Object");
    }

    boolean generated(Symbol owner) {
        return owner != null && emit.contains(owner.name.toString());
    }

    String methodName(MethodSymbol m) {
        String n = methodNames.get(m);
        if (n != null) return n;
        if (generated(m.owner)) throw new IllegalStateException("unnamed generated method " + m);
        return safe(m.name.toString());
    }

    static boolean isString(Type t) {
        return t != null && t.getTag() == TypeTag.CLASS && t.tsym.getQualifiedName().contentEquals("java.lang.String");
    }

    /** The JVM descriptor of a (method) type, erased: "(I[BLj;)V", as JDI prints it for j2pk bisect. */
    static String jvmDesc(Type t) {
        if (t instanceof Type.MethodType) {
            StringBuilder sb = new StringBuilder("(");
            for (Type p : t.getParameterTypes()) sb.append(jvmDesc(p));
            return sb.append(')').append(jvmDesc(t.getReturnType())).toString();
        }
        switch (t.getTag()) {
            case BYTE: return "B";
            case CHAR: return "C";
            case SHORT: return "S";
            case INT: return "I";
            case LONG: return "J";
            case FLOAT: return "F";
            case DOUBLE: return "D";
            case BOOLEAN: return "Z";
            case VOID: return "V";
            case ARRAY: return "[" + jvmDesc(((Type.ArrayType) t).elemtype);
            default: return "L" + t.tsym.flatName().toString().replace('.', '/') + ";";
        }
    }

    String type(Type t) {
        switch (t.getTag()) {
            case INT: return "jint";
            case BOOLEAN: return "jboolean";
            case BYTE: return "jbyte";
            case SHORT: return "jshort";
            case CHAR: return "jchar";
            case LONG: return "jlong";
            case FLOAT: return "jfloat";
            case DOUBLE: return "jdouble";
            case VOID: return "void";
            case ARRAY: return "Arr<" + type(((Type.ArrayType) t).elemtype) + ">";
            case CLASS: return "Ref<" + className(t.tsym) + ">";
            case BOT: return "std::nullptr_t";
            default: throw new IllegalStateException("unsupported type " + t + " " + t.getTag());
        }
    }

    static String className(Symbol s) {
        String n = s.name.toString();
        return CPP_RESERVED.contains(n) ? n + "_" : n;
    }

    static boolean isPrimitive(Type t) {
        switch (t.getTag()) {
            case INT: case BOOLEAN: case BYTE: case SHORT: case CHAR: case LONG: case FLOAT: case DOUBLE: return true;
            default: return false;
        }
    }

    // ---------------------------------------------------------------- output helpers

    void line(String s) {
        for (int i = 0; i < indent; i++) out.append("   ");
        out.append(s).append('\n');
    }

    String tmp(String base) {
        return "_" + base + (tmpCounter++);
    }

    // ---------------------------------------------------------------- header

    String header(List<JCClassDecl> classes) {
        StringBuilder h = new StringBuilder();
        h.append("// Generated by kit/java/J2Cpp.java from the port sources. Do not edit; run j2pk translate.\n");
        h.append("#pragma once\n#include \"jrt.h\"\n#include \"midp.h\"\n");
        // optional APIs, by the packages the games import (runtime/micro3d.h: Mascot Capsule v3)
        for (String[] api : OPTIONAL_APIS)
            if (IMPORTS.stream().anyMatch(i -> i.startsWith(api[0]))) h.append("#include \"").append(api[1]).append("\"\n");
        h.append("\nnamespace j2me {\n\n");
        for (JCClassDecl c : classes) h.append("struct ").append(c.name).append(";\n");
        h.append('\n');
        for (JCClassDecl c : classes) {
            Type baseType = cppBase(c.sym);
            String base = baseType == null || baseType.tsym == null || baseType.getTag() != TypeTag.CLASS || baseType.tsym.getQualifiedName().contentEquals("java.lang.Object") ? "Object" : className(baseType.tsym);
            h.append("struct ").append(c.name).append(" : ").append(base).append(" {\n");
            for (JCTree d : c.defs) {
                if (d instanceof JCVariableDecl) {
                    JCVariableDecl v = (JCVariableDecl) d;
                    String t = type(v.sym.type);
                    if (v.sym.isStatic()) h.append("   static inline ").append(t).append(' ').append(safe(v.name.toString())).append("{};\n");
                    else h.append("   ").append(t).append(' ').append(safe(v.name.toString())).append("{};\n");
                }
            }
            boolean hasCtor = false;
            for (JCTree d : c.defs) {
                if (!(d instanceof JCMethodDecl)) continue;
                JCMethodDecl m = (JCMethodDecl) d;
                if (m.name.contentEquals("<init>")) {
                    hasCtor = true;
                    if (twoPhase.contains(c.sym)) {
                        h.append("   void ").append(ctorNames.get(m.sym)).append('(').append(params(m)).append(");\n");
                        if ((c.sym.flags() & Flags.ABSTRACT) == 0)
                            h.append("   static Ref<").append(c.name).append("> new").append(ctorNames.get(m.sym).substring(4)).append('(').append(params(m)).append(");\n");
                    } else {
                        h.append("   ").append(c.name).append('(').append(params(m)).append(");\n");
                    }
                } else {
                    h.append("   ").append(m.sym.isStatic() ? "static " : "virtual ").append(type(m.sym.getReturnType())).append(' ')
                        .append(methodName(m.sym)).append('(').append(params(m)).append(m.body == null ? ") = 0;\n" : ");\n");
                }
            }
            if (hosted(c.sym)) h.append("   using ").append(base).append("::").append(base).append(";\n");
            else if (!hasCtor || twoPhase.contains(c.sym)) h.append("   ").append(c.name).append("();\n");
            h.append("   static void clinit();\n");
            h.append("   static inline int clinitState_ = 0; // 0 not started, 1 running, 2 done (the JVM's)\n");
            h.append("   static void portDumpStatics(StateSink& sink);\n");
            h.append("   static void portDumpObjects(StateSink& sink);\n");
            h.append("   virtual void portDumpFields(StateSink& sink);\n");
            h.append("   virtual void portDumpFieldObjects(StateSink& sink);\n");
            h.append("};\n\n");
        }
        h.append("} // namespace j2me\n");
        return h.toString();
    }

    String params(JCMethodDecl m) {
        StringBuilder sb = new StringBuilder();
        for (JCVariableDecl p : m.params) {
            if (sb.length() > 0) sb.append(", ");
            sb.append(type(p.sym.type)).append(' ').append(safe(p.name.toString()));
        }
        return sb.toString();
    }

    // ---------------------------------------------------------------- class bodies

    String source(JCClassDecl c) {
        out.setLength(0);
        currentClass = c.sym;
        line("// Generated by kit/java/J2Cpp.java from the port sources. Do not edit; run j2pk translate.");
        line("#include \"game_gen.h\"");
        line("");
        line("namespace j2me {");
        line("");
        List<JCVariableDecl> instanceInits = new ArrayList<>();
        // static initialization, in textual order, with the JVM's class initialization: once, the
        // superclass first, and another game class initialized at the statement that first touches
        // it (a static field, a static call, new), so a cycle runs as on the phone: `g` reads h.K, h's
        // initializer runs there and sees the g statics already set (portClinitAll calls each class
        // in clinit_order; a class already initialized returns at once).
        line("void " + c.name + "::clinit() {");
        indent++;
        line("if (clinitState_ != 0) return;");
        line("clinitState_ = 1;");
        Type superType = c.sym.getSuperclass();
        if (superType != null && generated(superType.tsym)) line(className(superType.tsym) + "::clinit();");
        for (JCTree d : c.defs) {
            if (d instanceof JCVariableDecl) {
                JCVariableDecl v = (JCVariableDecl) d;
                if (v.init == null) continue;
                if (v.sym.isStatic()) {
                    initTriggers(c.sym, v.init);
                    line(c.name + "::" + safe(v.name.toString()) + " = " + initExpr(v.init, v.sym.type) + ";");
                }
                else instanceInits.add(v);
            } else if (d instanceof JCBlock && (((JCBlock) d).flags & Flags.STATIC) != 0) {
                line("{");
                indent++;
                for (JCStatement st : ((JCBlock) d).stats) {
                    initTriggers(c.sym, st);
                    stmt(st);
                }
                indent--;
                line("}");
            }
        }
        line("clinitState_ = 2;");
        indent--;
        line("}");
        line("");
        boolean hasCtor = false;
        for (JCTree d : c.defs) {
            if (!(d instanceof JCMethodDecl)) continue;
            JCMethodDecl m = (JCMethodDecl) d;
            if (m.body == null) continue;  // abstract: pure virtual in the header
            tmpCounter = 0;
            if (m.name.contentEquals("<init>") && twoPhase.contains(c.sym)) {
                hasCtor = true;
                twoPhaseCtor(c, m, instanceInits);
            } else if (m.name.contentEquals("<init>")) {
                hasCtor = true;
                boolean chained = false, delegates = false;
                String init = "";
                for (JCStatement s : m.body.stats) {
                    if (isSuperOrThisCall(s)) {
                        JCMethodInvocation call = (JCMethodInvocation) ((JCExpressionStatement) s).expr;
                        chained = true;
                        // this(args): a C++ delegating constructor. Java runs the instance field
                        // initializers only in the constructor that calls super, so this one skips them.
                        if (TreeInfo.name(call.meth).contentEquals("this")) {
                            List<String> as = new ArrayList<>();
                            for (JCExpression a : call.args) as.add(expr(a));
                            init = " : " + c.name + "(" + String.join(", ", as) + ")";
                            delegates = true;
                            continue;
                        }
                        // super(args): a base-class initializer (args can only use the parameters)
                        if (!call.args.isEmpty()) {
                            List<String> as = new ArrayList<>();
                            for (JCExpression a : call.args) as.add(expr(a));
                            Type cb = cppBase(c.sym);
                            Symbol owner = cb != null && hosts.containsKey(cb.tsym) ? cb.tsym : TreeInfo.symbol(call.meth).owner;
                            init = " : " + className(owner) + "(" + String.join(", ", as) + ")";
                        }
                    }
                }
                line(c.name + "::" + c.name + "(" + params(m) + ")" + init + " {");
                indent++;
                if (LAZY.contains(c.name.toString())) line(c.name + "::clinit();");
                if (!delegates) for (JCVariableDecl v : instanceInits) line("this->" + safe(v.name.toString()) + " = " + initExpr(v.init, v.sym.type) + ";");
                for (JCStatement s : m.body.stats) if (!isSuperOrThisCall(s)) stmt(s);
                indent--;
                line("}");
            } else {
                line(type(m.sym.getReturnType()) + " " + c.name + "::" + methodName(m.sym) + "(" + params(m) + ") {");
                indent++;
                line("J2ME_CALL(\"" + c.name + "." + m.name + jvmDesc(m.sym.type) + "\");");
                if (m.sym.isStatic() && LAZY.contains(c.name.toString())) line(c.name + "::clinit();");
                // Java keeps the receiver alive for the whole call even if the last stored reference is cleared.
                if (!m.sym.isStatic()) line("Ref<" + c.name + "> _self(this);");
                for (JCStatement s : m.body.stats) stmt(s);
                indent--;
                line("}");
            }
            line("");
        }
        if (twoPhase.contains(c.sym) && hasCtor) {
            line(c.name + "::" + c.name + "() {");
            line("}");
            line("");
        }
        if (!hasCtor && !hosted(c.sym)) {
            line(c.name + "::" + c.name + "() {");
            indent++;
            if (LAZY.contains(c.name.toString())) line(c.name + "::clinit();");
            for (JCVariableDecl v : instanceInits) line("this->" + safe(v.name.toString()) + " = " + initExpr(v.init, v.sym.type) + ";");
            indent--;
            line("}");
            line("");
        }
        // Field-by-field state capture in class-file order, for the original-bytecode equivalence check.
        line("void " + c.name + "::portDumpStatics(StateSink& sink) {");
        indent++;
        for (JCVariableDecl d : fieldsInOrder(c))
            if (d.sym.isStatic())
                line("sink.put(\"" + d.name + "\", " + c.name + "::" + safe(d.name.toString()) + ");");
        indent--;
        line("}");
        line("");
        line("void " + c.name + "::portDumpFields(StateSink& sink) {");
        indent++;
        // inherited fields first, as the oracle walks the class chain from the top
        Type sup = c.sym.getSuperclass();
        if (sup != null && generated(sup.tsym)) line(className(sup.tsym) + "::portDumpFields(sink);");
        for (JCVariableDecl d : fieldsInOrder(c))
            if (!d.sym.isStatic())
                line("sink.put(\"" + d.name + "\", this->" + safe(d.name.toString()) + ");");
        indent--;
        line("}");
        line("");
        // Objects of the game's classes held in static fields (and one-dimensional arrays of them):
        // their fields, in field order. The oracle walks the same fields by reflection.
        line("void " + c.name + "::portDumpObjects(StateSink& sink) {");
        indent++;
        for (JCVariableDecl v : fieldsInOrder(c)) {
            if (!v.sym.isStatic()) continue;
            Type t = v.sym.type;
            String f = c.name + "::" + safe(v.name.toString());
            String label = c.name + "." + v.name;
            if (t.getTag() == TypeTag.CLASS && generated(t.tsym)) {
                line("if (" + f + " != nullptr) { sink.prefix = \"" + label + ".\"; " + f + "->portDumpFields(sink); }");
            } else if (t.getTag() == TypeTag.ARRAY && ((Type.ArrayType) t).elemtype.getTag() == TypeTag.CLASS
                    && generated(((Type.ArrayType) t).elemtype.tsym)) {
                line("if (" + f + " != nullptr) for (jint i = 0; i < " + f + ".length(); ++i) if (" + f + "[i] != nullptr) { sink.prefix = \""
                    + label + "[\" + std::to_string(i) + \"].\"; " + f + "[i]->portDumpFields(sink); }");
            }
        }
        indent--;
        line("}");
        line("");
        // Game objects held in this object's fields (port.json oracle.walk_canvas_objects, called on
        // the canvas), inherited fields first; EngineOracle walks the same.
        line("void " + c.name + "::portDumpFieldObjects(StateSink& sink) {");
        indent++;
        Type sup2 = c.sym.getSuperclass();
        if (sup2 != null && generated(sup2.tsym)) line(className(sup2.tsym) + "::portDumpFieldObjects(sink);");
        for (JCVariableDecl v : fieldsInOrder(c)) {
            if (v.sym.isStatic()) continue;
            Type t = v.sym.type;
            String f = "this->" + safe(v.name.toString());
            String label = c.name + "." + v.name;
            if (t.getTag() == TypeTag.CLASS && generated(t.tsym)) {
                line("if (" + f + " != nullptr) { sink.prefix = \"" + label + ".\"; " + f + "->portDumpFields(sink); }");
            } else if (t.getTag() == TypeTag.ARRAY && ((Type.ArrayType) t).elemtype.getTag() == TypeTag.CLASS
                    && generated(((Type.ArrayType) t).elemtype.tsym)) {
                line("if (" + f + " != nullptr) for (jint i = 0; i < " + f + ".length(); ++i) if (" + f + "[i] != nullptr) { sink.prefix = \""
                    + label + "[\" + std::to_string(i) + \"].\"; " + f + "[i]->portDumpFields(sink); }");
            }
        }
        indent--;
        line("}");
        line("");
        line("} // namespace j2me");
        return out.toString();
    }

    static boolean isSuperOrThisCall(JCStatement s) {
        if (!(s instanceof JCExpressionStatement)) return false;
        JCExpression e = ((JCExpressionStatement) s).expr;
        if (!(e instanceof JCMethodInvocation)) return false;
        JCExpression meth = ((JCMethodInvocation) e).meth;
        return meth instanceof JCIdent && (((JCIdent) meth).name.contentEquals("super") || ((JCIdent) meth).name.contentEquals("this"));
    }

    // ---------------------------------------------------------------- statements

    void block(JCStatement s) {
        if (s instanceof JCBlock) {
            for (JCStatement t : ((JCBlock) s).stats) stmt(t);
        } else {
            stmt(s);
        }
    }

    void stmt(JCStatement s) {
        if (s instanceof JCBlock) {
            line("{");
            indent++;
            for (JCStatement t : ((JCBlock) s).stats) stmt(t);
            indent--;
            line("}");
        } else if (s instanceof JCVariableDecl) {
            JCVariableDecl v = (JCVariableDecl) s;
            String t = type(v.sym.type);
            if (v.init == null) line(t + " " + safe(v.name.toString()) + "{};");
            else line(t + " " + safe(v.name.toString()) + " = " + initExpr(v.init, v.sym.type) + ";");
        } else if (s instanceof JCExpressionStatement) {
            line(expr(((JCExpressionStatement) s).expr) + ";");
        } else if (s instanceof JCIf) {
            JCIf i = (JCIf) s;
            line("if (" + expr(i.cond) + ") {");
            indent++;
            block(i.thenpart);
            indent--;
            JCStatement e = i.elsepart;
            while (e instanceof JCIf) {
                JCIf ei = (JCIf) e;
                // nested else-if needs its own scope when the condition is sequenced, so keep it simple
                line("} else if (" + expr(ei.cond) + ") {");
                indent++;
                block(ei.thenpart);
                indent--;
                e = ei.elsepart;
            }
            if (e != null) {
                line("} else {");
                indent++;
                block(e);
                indent--;
            }
            line("}");
        } else if (s instanceof JCWhileLoop && spinWait(((JCWhileLoop) s).cond, ((JCWhileLoop) s).body)) {
            spinLoop(((JCWhileLoop) s).cond);
        } else if (s instanceof JCDoWhileLoop && spinWait(((JCDoWhileLoop) s).cond, ((JCDoWhileLoop) s).body)) {
            spinLoop(((JCDoWhileLoop) s).cond);
        } else if (s instanceof JCWhileLoop) {
            loop("while (" + expr(((JCWhileLoop) s).cond) + ") {", ((JCWhileLoop) s).body, "}", null);
        } else if (s instanceof JCDoWhileLoop) {
            loop("do {", ((JCDoWhileLoop) s).body, "} while (" + expr(((JCDoWhileLoop) s).cond) + ");", null);
        } else if (s instanceof JCForLoop) {
            JCForLoop f = (JCForLoop) s;
            line("{");
            indent++;
            for (JCStatement i : f.init) stmt(i);
            StringBuilder step = new StringBuilder();
            for (JCExpressionStatement e : f.step) {
                if (step.length() > 0) step.append(", ");
                step.append(expr(e.expr));
            }
            loop("for (; " + (f.cond == null ? "" : expr(f.cond)) + "; " + step + ") {", f.body, "}", null);
            indent--;
            line("}");
        } else if (s instanceof JCLabeledStatement) {
            JCLabeledStatement l = (JCLabeledStatement) s;
            String label = l.label.toString();
            JCStatement body = l.body;
            if (body instanceof JCWhileLoop) {
                loop("while (" + expr(((JCWhileLoop) body).cond) + ") {", ((JCWhileLoop) body).body, "}", label);
            } else if (body instanceof JCDoWhileLoop) {
                loop("do {", ((JCDoWhileLoop) body).body, "} while (" + expr(((JCDoWhileLoop) body).cond) + ");", label);
            } else if (body instanceof JCForLoop) {
                JCForLoop f = (JCForLoop) body;
                line("{");
                indent++;
                for (JCStatement i : f.init) stmt(i);
                StringBuilder step = new StringBuilder();
                for (JCExpressionStatement e : f.step) {
                    if (step.length() > 0) step.append(", ");
                    step.append(expr(e.expr));
                }
                loop("for (; " + (f.cond == null ? "" : expr(f.cond)) + "; " + step + ") {", f.body, "}", label);
                indent--;
                line("}");
            } else {
                line("{");
                indent++;
                block(body);
                indent--;
                line("}");
            }
            line("brk_" + label + ":;");
        } else if (s instanceof JCSwitch) {
            switchStmt((JCSwitch) s);
        } else if (s instanceof JCReturn) {
            JCReturn r = (JCReturn) s;
            line(r.expr == null ? "return;" : "return " + expr(r.expr) + ";");
        } else if (s instanceof JCBreak) {
            JCBreak b = (JCBreak) s;
            line(b.label == null ? "break;" : "goto brk_" + b.label + ";");
        } else if (s instanceof JCContinue) {
            JCContinue c = (JCContinue) s;
            line(c.label == null ? "continue;" : "goto cont_" + c.label + ";");
        } else if (s instanceof JCTry) {
            JCTry t = (JCTry) s;
            if (t.resources != null && !t.resources.isEmpty()) throw new IllegalStateException("try-with-resources unsupported");
            boolean fin = t.finalizer != null;
            if (fin) {
                // finally: a scope guard (jrt.h jfinally) around the try, so it runs on every way out
                if (jumpsOut(t.finalizer)) throw new IllegalStateException("finally with return/break/continue unsupported");
                line("{");
                indent++;
                line("auto " + tmp("fin") + " = jfinally([&] {");
                indent++;
                block(t.finalizer);
                indent--;
                line("});");
                if (t.catchers.isEmpty()) {
                    line("{");
                    indent++;
                    block(t.body);
                    indent--;
                    line("}");
                    indent--;
                    line("}");
                    return;
                }
            }
            line("try {");
            indent++;
            block(t.body);
            indent--;
            if (t.catchers.size() == 1) {
                JCCatch c = t.catchers.get(0);
                String ex = tmp("ex");
                line("} catch (JavaThrow& " + ex + ") {");
                indent++;
                line(type(c.param.sym.type) + " " + safe(c.param.name.toString()) + " = jcaught<" + className(c.param.sym.type.tsym) + ">(" + ex + ");");
                block(c.body);
                indent--;
            } else {
                // several catch clauses: one C++ handler choosing the first clause whose type matches
                // (jrt.h jcatches); the last takes the rest, as a single clause does
                String ex = tmp("ex");
                line("} catch (JavaThrow& " + ex + ") {");
                indent++;
                for (int i = 0; i < t.catchers.size(); i++) {
                    JCCatch c = t.catchers.get(i);
                    String cls = className(c.param.sym.type.tsym);
                    boolean last = i == t.catchers.size() - 1;
                    line((i == 0 ? "if (" : "} else if (") + (last ? "true" : "jcatches<" + cls + ">(" + ex + ")") + ") {");
                    indent++;
                    line(type(c.param.sym.type) + " " + safe(c.param.name.toString()) + " = jcaught<" + cls + ">(" + ex + ");");
                    block(c.body);
                    indent--;
                }
                line("}");
                indent--;
            }
            line("}");
            if (fin) {
                indent--;
                line("}");
            }
        } else if (s instanceof JCThrow) {
            line("throw JavaThrow(" + expr(((JCThrow) s).expr) + ");");
        } else if (s instanceof JCSynchronized) {
            stmt(((JCSynchronized) s).body);
        } else if (s instanceof JCSkip) {
            line(";");
        } else {
            throw new IllegalStateException("unsupported statement " + s.getClass() + ": " + s);
        }
    }

    /**
     * A busy wait for another thread: a loop with an empty body whose condition only reads (no call,
     * assignment, increment or allocation), `while (this.ar[0] != null) {}`. On the phone the paint or
     * timer thread ends it; under the scheduler nothing else runs while it spins, so every iteration
     * yields (Thread.yield: the clock advances and a pending repaint is painted). A run that ends
     * behaves exactly as before; one that would spin forever now lets the other thread run.
     * j2pk oracle gives the original class files the same yield (kit/java/SpinYield.java).
     */
    static boolean spinWait(JCExpression cond, JCStatement body) {
        boolean empty = body instanceof JCSkip || (body instanceof JCBlock && ((JCBlock) body).stats.isEmpty());
        if (!empty || cond == null) return false;
        boolean[] pure = {true};
        new TreeScanner() {
            @Override public void visitApply(JCMethodInvocation t) { pure[0] = false; }
            @Override public void visitAssign(JCAssign t) { pure[0] = false; }
            @Override public void visitAssignop(JCAssignOp t) { pure[0] = false; }
            @Override public void visitNewClass(JCNewClass t) { pure[0] = false; }
            @Override public void visitNewArray(JCNewArray t) { pure[0] = false; }
            @Override public void visitUnary(JCUnary t) {
                switch (t.getTag()) {
                    case PREINC: case PREDEC: case POSTINC: case POSTDEC: pure[0] = false; break;
                    default: super.visitUnary(t);
                }
            }
        }.scan(cond);
        return pure[0];
    }

    void spinLoop(JCExpression cond) {
        line("while (" + expr(cond) + ") {");
        indent++;
        line("Thread::yield(); // a busy wait for another thread (spinWait)");
        indent--;
        line("}");
    }

    /** The game's method and constructor bodies, and each class's instance initializers (the code a
     *  constructor runs besides its body), for initTriggers' walk through calls. */
    final Map<Symbol, JCMethodDecl> bodies = new HashMap<>();
    final Map<Symbol, List<JCTree>> instanceInitCode = new HashMap<>();
    /** Per method or constructor: the game classes it touches, directly or through its calls. */
    final Map<Symbol, java.util.LinkedHashSet<Symbol>> touchCache = new HashMap<>();

    void indexBodies(JCClassDecl c) {
        List<JCTree> inits = new ArrayList<>();
        for (JCTree d : c.defs) {
            if (d instanceof JCMethodDecl && ((JCMethodDecl) d).body != null) bodies.put(((JCMethodDecl) d).sym, (JCMethodDecl) d);
            else if (d instanceof JCVariableDecl && !((JCVariableDecl) d).sym.isStatic() && ((JCVariableDecl) d).init != null) inits.add(((JCVariableDecl) d).init);
            else if (d instanceof JCBlock && (((JCBlock) d).flags & Flags.STATIC) == 0) inits.add(d);
        }
        instanceInitCode.put(c.sym, inits);
    }

    /** `Y::clinit();` for each other game class the static initializer code `tree` touches (static
     *  field, static method, new), in order of first appearance: the JVM initializes it there. The
     *  code of the game's methods and constructors it calls counts too (the JVM initializes a class
     *  the first time any code touches it): `a = new b_f()` whose constructor reads b_e.C initializes
     *  b_e before that statement (Devil May Cry 4). */
    void initTriggers(Symbol self, JCTree tree) {
        java.util.LinkedHashSet<Symbol> touched = new java.util.LinkedHashSet<>();
        touches(tree, touched, new HashSet<>());
        for (Symbol k : touched) if (k != self) line(className(k) + "::clinit();");
    }

    /** The game classes `tree` touches, in execution order, following calls into game code. */
    void touches(JCTree tree, java.util.LinkedHashSet<Symbol> out, Set<Symbol> visiting) {
        new TreeScanner() {
            void touch(Symbol owner) {
                if (owner != null && generated(owner)) out.add(owner);
            }
            void enter(Symbol method) {
                if (method == null || !bodies.containsKey(method) || visiting.contains(method)) return;
                java.util.LinkedHashSet<Symbol> cached = touchCache.get(method);
                if (cached == null) {
                    visiting.add(method);
                    cached = new java.util.LinkedHashSet<>();
                    if (method.isConstructor()) {
                        // the instance initializers run after the super() call; scanning them first only
                        // matters when both touch an uninitialized class, which the order below keeps
                        for (JCTree init : instanceInitCode.getOrDefault(method.owner, Collections.emptyList()))
                            touches(init, cached, visiting);
                    }
                    touches(bodies.get(method).body, cached, visiting);
                    visiting.remove(method);
                    touchCache.put(method, cached);
                }
                out.addAll(cached);
            }
            @Override public void visitSelect(JCFieldAccess t) {
                super.visitSelect(t);
                if (t.sym != null && t.sym.isStatic() && (t.sym.kind == Kinds.Kind.VAR || t.sym.kind == Kinds.Kind.MTH)) touch(t.sym.owner);
            }
            @Override public void visitIdent(JCIdent t) {
                if (t.sym != null && t.sym.isStatic() && (t.sym.kind == Kinds.Kind.VAR || t.sym.kind == Kinds.Kind.MTH)) touch(t.sym.owner);
            }
            @Override public void visitApply(JCMethodInvocation t) {
                super.visitApply(t);
                enter(TreeInfo.symbol(t.meth));
            }
            @Override public void visitNewClass(JCNewClass t) {
                super.visitNewClass(t);
                if (t.type != null) touch(t.type.tsym);
                enter(t.constructor);
            }
            @Override public void visitClassDef(JCClassDecl t) {}
            @Override public void visitLambda(JCLambda t) {}
        }.scan(tree);
    }

    /** A return, or a break/continue leaving the tree (one not inside a loop or switch of its own). */
    static boolean jumpsOut(JCTree tree) {
        boolean[] found = {false};
        new TreeScanner() {
            int loops = 0;
            @Override public void visitReturn(JCReturn r) { found[0] = true; }
            @Override public void visitBreak(JCBreak b) { if (loops == 0 || b.label != null) found[0] = true; }
            @Override public void visitContinue(JCContinue c) { if (loops == 0 || c.label != null) found[0] = true; }
            @Override public void visitForLoop(JCForLoop l) { loops++; super.visitForLoop(l); loops--; }
            @Override public void visitForeachLoop(JCEnhancedForLoop l) { loops++; super.visitForeachLoop(l); loops--; }
            @Override public void visitWhileLoop(JCWhileLoop l) { loops++; super.visitWhileLoop(l); loops--; }
            @Override public void visitDoLoop(JCDoWhileLoop l) { loops++; super.visitDoLoop(l); loops--; }
            @Override public void visitSwitch(JCSwitch sw) { loops++; super.visitSwitch(sw); loops--; }
            @Override public void visitClassDef(JCClassDecl c) {}
            @Override public void visitLambda(JCLambda l) {}
        }.scan(tree);
        return found[0];
    }

    void loop(String head, JCStatement body, String tail, String label) {
        line(head);
        indent++;
        if (label != null) {
            line("{");
            indent++;
            block(body);
            indent--;
            line("}");
            line("cont_" + label + ":;");
        } else {
            block(body);
        }
        indent--;
        line(tail);
    }

    void switchStmt(JCSwitch sw) {
        // Java case groups share one scope; hoist their direct declarations so C++ jumps do not bypass initialization.
        line("{");
        indent++;
        for (JCCase c : sw.cases)
            for (JCStatement st : c.stats)
                if (st instanceof JCVariableDecl) {
                    JCVariableDecl v = (JCVariableDecl) st;
                    line(type(v.sym.type) + " " + safe(v.name.toString()) + "{};");
                }
        line("switch (" + expr(sw.selector) + ") {");
        indent++;
        for (JCCase c : sw.cases) {
            for (JCCaseLabel l : c.labels) {
                if (l instanceof JCConstantCaseLabel) line("case " + expr(((JCConstantCaseLabel) l).expr) + ":");
                else if (l instanceof JCDefaultCaseLabel) line("default:");
                else throw new IllegalStateException("unsupported case label");
            }
            indent++;
            for (JCStatement st : c.stats) {
                if (st instanceof JCVariableDecl) {
                    JCVariableDecl v = (JCVariableDecl) st;
                    if (v.init != null) line(safe(v.name.toString()) + " = " + initExpr(v.init, v.sym.type) + ";");
                } else {
                    stmt(st);
                }
            }
            if (c.stats.isEmpty()) line(";");
            indent--;
        }
        indent--;
        line("}");
        indent--;
        line("}");
    }

    // ---------------------------------------------------------------- side-effect analysis

    static final class Fx {
        boolean call, writesShared, readsShared;
        final Set<Symbol> readsLocal = new HashSet<>(), writesLocal = new HashSet<>();

        boolean pure() {
            return !call && !writesShared && writesLocal.isEmpty();
        }
    }

    static boolean isLocal(Symbol s) {
        return s != null && s.kind == Kinds.Kind.VAR && s.owner != null && s.owner.kind != Kinds.Kind.TYP;
    }

    static boolean isConstant(Symbol s) {
        return s instanceof VarSymbol && ((VarSymbol) s).getConstValue() != null;
    }

    static boolean pureCall(MethodSymbol m) {
        String owner = m.owner.getQualifiedName().toString();
        if (owner.equals("java.lang.Math")) return true;
        if (owner.equals("java.lang.String")) return !m.name.contentEquals("getClass");
        return false;
    }

    static Fx fx(JCTree tree) {
        Fx f = new Fx();
        if (tree == null) return f;
        new TreeScanner() {
            void target(JCExpression lhs, boolean alsoRead) {
                lhs = TreeInfo.skipParens(lhs);
                if (lhs instanceof JCIdent && isLocal(((JCIdent) lhs).sym)) {
                    f.writesLocal.add(((JCIdent) lhs).sym);
                    if (alsoRead) f.readsLocal.add(((JCIdent) lhs).sym);
                } else {
                    f.writesShared = true;
                    if (alsoRead) f.readsShared = true;
                    if (lhs instanceof JCFieldAccess) scan(((JCFieldAccess) lhs).selected);
                    else if (lhs instanceof JCArrayAccess) {
                        scan(((JCArrayAccess) lhs).indexed);
                        scan(((JCArrayAccess) lhs).index);
                    }
                }
            }

            @Override public void visitApply(JCMethodInvocation t) {
                Symbol s = TreeInfo.symbol(t.meth);
                if (!(s instanceof MethodSymbol && pureCall((MethodSymbol) s))) f.call = true;
                if (t.meth instanceof JCFieldAccess) scan(((JCFieldAccess) t.meth).selected);
                scan(t.args);
            }

            @Override public void visitNewClass(JCNewClass t) {
                f.call = true;
                scan(t.args);
            }

            @Override public void visitIdent(JCIdent t) {
                if (t.sym == null || t.sym.kind != Kinds.Kind.VAR || isConstant(t.sym)) return;
                if (isLocal(t.sym)) f.readsLocal.add(t.sym);
                else f.readsShared = true;
            }

            @Override public void visitSelect(JCFieldAccess t) {
                if (t.sym != null && t.sym.kind == Kinds.Kind.VAR && !isConstant(t.sym) && !t.name.contentEquals("length")) f.readsShared = true;
                if (t.sym != null && t.sym.kind == Kinds.Kind.VAR && !t.sym.isStatic()) scan(t.selected);
            }

            @Override public void visitIndexed(JCArrayAccess t) {
                f.readsShared = true;
                super.visitIndexed(t);
            }

            @Override public void visitAssign(JCAssign t) {
                target(t.lhs, false);
                scan(t.rhs);
            }

            @Override public void visitAssignop(JCAssignOp t) {
                target(t.lhs, true);
                scan(t.rhs);
            }

            @Override public void visitUnary(JCUnary t) {
                switch (t.getTag()) {
                    case PREINC: case PREDEC: case POSTINC: case POSTDEC:
                        target(t.arg, true);
                        break;
                    default:
                        scan(t.arg);
                }
            }
        }.scan(tree);
        return f;
    }

    /** True when evaluating b before a (instead of Java's a-then-b) could change the result. */
    static boolean conflict(Fx a, Fx b) {
        if (a.pure() && b.pure()) return false;
        if (a.call && (b.readsShared || b.writesShared || b.call)) return true;
        if (b.call && (a.readsShared || a.writesShared)) return true;
        if (a.writesShared && (b.readsShared || b.writesShared)) return true;
        if (b.writesShared && a.readsShared) return true;
        for (Symbol s : a.writesLocal) if (b.readsLocal.contains(s) || b.writesLocal.contains(s)) return true;
        for (Symbol s : b.writesLocal) if (a.readsLocal.contains(s)) return true;
        return false;
    }

    static boolean anyConflict(List<? extends JCTree> parts) {
        List<Fx> fxs = new ArrayList<>();
        for (JCTree p : parts) fxs.add(fx(p));
        for (int i = 0; i < fxs.size(); i++)
            for (int k = i + 1; k < fxs.size(); k++)
                if (conflict(fxs.get(i), fxs.get(k))) return true;
        return false;
    }

    // ---------------------------------------------------------------- expressions

    String initExpr(JCExpression init, Type declared) {
        if (init instanceof JCNewArray && ((JCNewArray) init).elemtype == null) return arrayInit((JCNewArray) init, declared);
        return expr(init);
    }

    String constant(Object v, Type t) {
        switch (t.getTag()) {
            case BOOLEAN: return ((v instanceof Boolean) ? (Boolean) v : ((Number) v).intValue() != 0) ? "true" : "false";
            case CHAR: {
                int c = (v instanceof Character) ? (Character) v : ((Number) v).intValue();
                return "((jchar)" + c + ")";
            }
            case BYTE: return "((jbyte)" + ((Number) v).intValue() + ")";
            case SHORT: return "((jshort)" + ((Number) v).intValue() + ")";
            case INT: {
                int i = ((Number) v).intValue();
                return i == Integer.MIN_VALUE ? "(-2147483647 - 1)" : Integer.toString(i);
            }
            case LONG: {
                long l = ((Number) v).longValue();
                return l == Long.MIN_VALUE ? "(-INT64_C(9223372036854775807) - 1)" : "INT64_C(" + l + ")";
            }
            case FLOAT: return floatLiteral(((Number) v).floatValue());
            case DOUBLE: return doubleLiteral(((Number) v).doubleValue());
            case CLASS:
                if (v instanceof String) return stringLiteral((String) v);
                throw new IllegalStateException("constant " + v);
            default:
                throw new IllegalStateException("constant type " + t);
        }
    }

    /** An exact C++ float constant: a hex literal, or the runtime's NaN / infinity helpers. */
    static String floatLiteral(float f) {
        if (Float.isNaN(f)) return "jfloat_nan()";
        if (Float.isInfinite(f)) return f > 0 ? "jfloat_inf()" : "(-jfloat_inf())";
        return "((jfloat)" + Float.toHexString(f) + "f)";
    }

    static String doubleLiteral(double d) {
        if (Double.isNaN(d)) return "jdouble_nan()";
        if (Double.isInfinite(d)) return d > 0 ? "jdouble_inf()" : "(-jdouble_inf())";
        return "((jdouble)" + Double.toHexString(d) + ")";
    }

    static boolean isFloating(Type t) {
        return t != null && (t.getTag() == TypeTag.FLOAT || t.getTag() == TypeTag.DOUBLE);
    }

    static boolean isIntegral(Type t) {
        if (t == null) return false;
        switch (t.getTag()) {
            case INT: case BYTE: case SHORT: case CHAR: case LONG: return true;
            default: return false;
        }
    }

    /**
     * A primitive conversion with Java semantics: floating to integral saturates and maps NaN to 0
     * (f2i / f2l / d2i / d2l, then i2b / i2s / i2c), which a plain C++ cast leaves undefined.
     */
    String convert(Type to, Type from, String e) {
        if (isFloating(from) && isIntegral(to)) {
            String wide = to.getTag() == TypeTag.LONG ? "jf2l(" + e + ")" : "jf2i(" + e + ")";
            return to.getTag() == TypeTag.LONG || to.getTag() == TypeTag.INT ? wide : "((" + type(to) + ")" + wide + ")";
        }
        return "((" + type(to) + ")(" + e + "))";
    }

    static String stringLiteral(String s) {
        StringBuilder sb = new StringBuilder("jlit(u\"");
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '"' || c == '\\') sb.append('\\').append(c);
            else if (c == '\n') sb.append("\\n");
            else if (c == '\r') sb.append("\\r");
            else if (c == '\t') sb.append("\\t");
            else if (c >= 32 && c < 127) sb.append(c);
            // a hex escape holds any UTF-16 unit (\\u may not name controls or surrogates); the
            // literal ends there so a following hex digit is not read into it
            else sb.append(String.format("\\x%04x\" u\"", (int) c));
        }
        // a \0 inside would end a C string: pass the length (Java strings may hold any char)
        return s.indexOf('\0') >= 0 ? sb.append("\", ").append(s.length()).append(")").toString() : sb.append("\")").toString();
    }

    String arrayInit(JCNewArray n, Type arrayType) {
        Type elem = ((Type.ArrayType) arrayType).elemtype;
        StringBuilder sb = new StringBuilder(type(arrayType) + "::of({");
        boolean first = true;
        for (JCExpression e : n.elems) {
            if (!first) sb.append(", ");
            first = false;
            if (e instanceof JCNewArray && ((JCNewArray) e).elemtype == null) sb.append(arrayInit((JCNewArray) e, elem));
            else if (isPrimitive(elem)) sb.append('(').append(type(elem)).append(")(").append(expr(e)).append(')');
            else sb.append(type(elem)).append('(').append(expr(e)).append(')');
        }
        return sb.append("})").toString();
    }

    /** Wraps parts in a lambda that evaluates them strictly left to right. */
    String sequenced(List<String> parts, java.util.function.Function<List<String>, String> build) {
        StringBuilder sb = new StringBuilder("([&]{ ");
        List<String> names = new ArrayList<>();
        for (String p : parts) {
            String n = tmp("t");
            names.add(n);
            sb.append("auto ").append(n).append(" = ").append(p).append("; ");
        }
        return sb.append("return ").append(build.apply(names)).append("; }())").toString();
    }

    String expr(JCExpression e) {
        if (e instanceof JCParens) return "(" + expr(((JCParens) e).expr) + ")";
        if (e instanceof JCLiteral) {
            JCLiteral l = (JCLiteral) e;
            if (l.typetag == TypeTag.BOT) return "nullptr";
            return constant(l.value, l.type);
        }
        if (e instanceof JCIdent) {
            JCIdent id = (JCIdent) e;
            Symbol s = id.sym;
            if (s.kind == Kinds.Kind.TYP) return className(s);
            if (id.name.contentEquals("this") || id.name.contentEquals("super")) return "this";
            if (s.kind == Kinds.Kind.VAR) {
                if (isConstant(s)) return constant(((VarSymbol) s).getConstValue(), s.type);
                if (isLocal(s)) return safe(id.name.toString());
                if (s.isStatic()) return className(s.owner) + "::" + safe(id.name.toString());
                return "this->" + safe(id.name.toString());
            }
            throw new IllegalStateException("ident " + e);
        }
        if (e instanceof JCFieldAccess) {
            JCFieldAccess fa = (JCFieldAccess) e;
            Symbol s = fa.sym;
            if (s.kind == Kinds.Kind.TYP) return className(s);
            if (s.kind == Kinds.Kind.VAR) {
                if (isConstant(s)) return constant(((VarSymbol) s).getConstValue(), s.type);
                if (fa.name.contentEquals("length") && fa.selected.type.getTag() == TypeTag.ARRAY) return "(" + expr(fa.selected) + ").length()";
                if (s.isStatic()) return className(s.owner) + "::" + safe(fa.name.toString());
                if (fa.selected instanceof JCIdent && ((JCIdent) fa.selected).name.contentEquals("super"))
                    return "this->" + className(s.owner) + "::" + safe(fa.name.toString());
                return "(" + expr(fa.selected) + ")->" + safe(fa.name.toString());
            }
            throw new IllegalStateException("select " + e);
        }
        if (e instanceof JCArrayAccess) {
            JCArrayAccess a = (JCArrayAccess) e;
            if (conflict(fx(a.indexed), fx(a.index)))
                return sequenced(Arrays.asList(expr(a.indexed), expr(a.index)), n -> n.get(0) + "[" + n.get(1) + "]");
            return "(" + expr(a.indexed) + ")[" + expr(a.index) + "]";
        }
        if (e instanceof JCMethodInvocation) return call((JCMethodInvocation) e);
        if (e instanceof JCNewClass) {
            JCNewClass n = (JCNewClass) e;
            List<String> args = new ArrayList<>();
            for (JCExpression a : n.args) args.add(expr(a));
            String cls = className(n.type.tsym);
            // a two-phase class (findTwoPhase): its factory allocates and then runs the constructor
            String make = twoPhase.contains(n.type.tsym) && ctorNames.containsKey(n.constructor)
                ? cls + "::new" + ctorNames.get(n.constructor).substring(4) : "jnew<" + cls + ">";
            if (anyConflict(n.args)) return sequenced(args, names -> make + "(" + String.join(", ", names) + ")");
            return make + "(" + String.join(", ", args) + ")";
        }
        if (e instanceof JCNewArray) {
            JCNewArray n = (JCNewArray) e;
            if (n.elems != null) return arrayInit(n, n.type);
            List<String> dims = new ArrayList<>();
            for (JCExpression d : n.dims) dims.add(expr(d));
            if (anyConflict(n.dims)) return sequenced(dims, names -> "jnewarray<" + type(n.type) + ">(" + String.join(", ", names) + ")");
            return "jnewarray<" + type(n.type) + ">(" + String.join(", ", dims) + ")";
        }
        if (e instanceof JCTypeCast) {
            JCTypeCast c = (JCTypeCast) e;
            if (isPrimitive(c.type)) return convert(c.type, c.expr.type, expr(c.expr));
            return "jcast<" + type(c.type) + ">(" + expr(c.expr) + ")";
        }
        if (e instanceof JCConditional) {
            JCConditional c = (JCConditional) e;
            String t = expr(c.truepart), f = expr(c.falsepart);
            if (!isPrimitive(c.type)) {
                t = type(c.type) + "(" + t + ")";
                f = type(c.type) + "(" + f + ")";
            } else if (c.truepart.type.getTag() != c.falsepart.type.getTag()) {
                t = "(" + type(c.type) + ")(" + t + ")";
                f = "(" + type(c.type) + ")(" + f + ")";
            }
            return "(" + expr(c.cond) + " ? " + t + " : " + f + ")";
        }
        if (e instanceof JCInstanceOf) {
            JCInstanceOf i = (JCInstanceOf) e;
            return "jinstanceof<" + className(((JCExpression) i.pattern).type.tsym) + ">(" + expr(i.expr) + ")";
        }
        if (e instanceof JCUnary) return unary((JCUnary) e);
        if (e instanceof JCBinary) return binary((JCBinary) e);
        if (e instanceof JCAssign) return assign((JCAssign) e);
        if (e instanceof JCAssignOp) return assignOp((JCAssignOp) e);
        throw new IllegalStateException("unsupported expression " + e.getClass() + ": " + e);
    }

    String call(JCMethodInvocation inv) {
        MethodSymbol m = (MethodSymbol) TreeInfo.symbol(inv.meth);
        String name = methodName(m);
        // a private method is never dispatched virtually in Java (invokespecial): call the owner's,
        // not a subclass method that happens to have the same name and parameters
        String member = (m.flags() & Flags.PRIVATE) != 0 && generated(m.owner) ? className(m.owner) + "::" + name : name;
        List<JCTree> parts = new ArrayList<>();
        List<String> strs = new ArrayList<>();
        final String prefix;
        boolean hasReceiver = false;
        if (m.isStatic()) {
            prefix = className(m.owner) + "::" + name;
        } else if (inv.meth instanceof JCIdent) {
            prefix = "this->" + member;
        } else {
            JCExpression recv = ((JCFieldAccess) inv.meth).selected;
            if (recv instanceof JCIdent && ((JCIdent) recv).name.contentEquals("this")) {
                prefix = "this->" + member;
            } else if (recv instanceof JCIdent && ((JCIdent) recv).name.contentEquals("super")) {
                prefix = className(m.owner) + "::" + name;
            } else {
                hasReceiver = true;
                parts.add(recv);
                strs.add(expr(recv));
                prefix = "->" + member;
            }
        }
        List<? extends Type> paramTypes = m.type.getParameterTypes();
        int i = 0;
        for (JCExpression a : inv.args) {
            parts.add(a);
            String s = expr(a);
            // keep overload selection identical to javac's when the runtime overloads a name
            Type pt = i < paramTypes.size() ? paramTypes.get(i) : null;
            if (pt != null && !generated(m.owner) && isPrimitive(pt) && a.type.getTag() != pt.getTag()) s = "(" + type(pt) + ")(" + s + ")";
            strs.add(s);
            i++;
        }
        final boolean recv = hasReceiver;
        if (anyConflict(parts)) {
            return sequenced(strs, n -> recv
                ? n.get(0) + prefix + "(" + String.join(", ", n.subList(1, n.size())) + ")"
                : prefix + "(" + String.join(", ", n) + ")");
        }
        return recv
            ? "(" + strs.get(0) + ")" + prefix + "(" + String.join(", ", strs.subList(1, strs.size())) + ")"
            : prefix + "(" + String.join(", ", strs) + ")";
    }

    /** Java int/long +, -, * and negation wrap; plain C++ signed arithmetic would be undefined on overflow. */
    static String wrapBits(Type t) {
        TypeTag tag = t.getTag();
        return tag == TypeTag.LONG ? "64" : tag == TypeTag.INT ? "32" : null;
    }

    String unary(JCUnary u) {
        if (u.type.constValue() != null && isPrimitive(u.type)) return constant(u.type.constValue(), u.type);
        String a = expr(u.arg);
        switch (u.getTag()) {
            case NEG: return wrapBits(u.type) != null ? "jneg" + wrapBits(u.type) + "(" + a + ")" : "(-" + a + ")";
            case POS: return "(+" + a + ")";
            case NOT: return "(!" + a + ")";
            case COMPL: return "(~" + a + ")";
            case PREINC: case PREDEC: case POSTINC: case POSTDEC: {
                String op = (u.getTag() == JCTree.Tag.PREINC || u.getTag() == JCTree.Tag.POSTINC) ? "++" : "--";
                boolean pre = u.getTag() == JCTree.Tag.PREINC || u.getTag() == JCTree.Tag.PREDEC;
                JCExpression arg = TreeInfo.skipParens(u.arg);
                if (arg instanceof JCArrayAccess) {
                    JCArrayAccess aa = (JCArrayAccess) arg;
                    if (conflict(fx(aa.indexed), fx(aa.index)))
                        return sequenced(Arrays.asList(expr(aa.indexed), expr(aa.index)),
                            n -> pre ? op + n.get(0) + "[" + n.get(1) + "]" : n.get(0) + "[" + n.get(1) + "]" + op);
                }
                return pre ? "(" + op + a + ")" : "(" + a + op + ")";
            }
            default:
                throw new IllegalStateException("unary " + u);
        }
    }

    static boolean nonZeroLiteral(JCExpression e) {
        Object v = e.type.constValue();
        if (!(v instanceof Number)) return false;
        long l = ((Number) v).longValue();
        return l != 0 && l != -1;
    }

    /** op applied to already evaluated operand strings, with Java semantics for the given result type. */
    String apply(JCTree.Tag tag, Type result, String a, String b, boolean safeDivisor) {
        boolean wide = result.getTag() == TypeTag.LONG;
        String bits = wide ? "64" : "32";
        String cast = wide ? "(jlong)" : "(jint)";
        if (isFloating(result)) {
            // IEEE arithmetic in the result type: no wrap helpers; x / 0 is an infinity or NaN; % is fmod
            if (tag == JCTree.Tag.DIV) return "(" + a + " / " + b + ")";
            if (tag == JCTree.Tag.MOD) return "((" + type(result) + ")std::fmod(" + a + ", " + b + "))";
        }
        switch (tag) {
            case PLUS: return wrapBits(result) != null ? "jadd" + bits + "(" + a + ", " + b + ")" : "(" + a + " + " + b + ")";
            case MINUS: return wrapBits(result) != null ? "jsub" + bits + "(" + a + ", " + b + ")" : "(" + a + " - " + b + ")";
            case MUL: return wrapBits(result) != null ? "jmul" + bits + "(" + a + ", " + b + ")" : "(" + a + " * " + b + ")";
            case DIV: return safeDivisor ? "(" + a + " / " + b + ")" : "jdiv" + bits + "(" + a + ", " + b + ")";
            case MOD: return safeDivisor ? "(" + a + " % " + b + ")" : "jrem" + bits + "(" + a + ", " + b + ")";
            case SL: return "jshl" + bits + "(" + cast + "(" + a + "), (jint)(" + b + "))";
            case SR: return "jshr" + bits + "(" + cast + "(" + a + "), (jint)(" + b + "))";
            case USR: return "jushr" + bits + "(" + cast + "(" + a + "), (jint)(" + b + "))";
            case BITAND: return "(" + a + " & " + b + ")";
            case BITOR: return "(" + a + " | " + b + ")";
            case BITXOR: return "(" + a + " ^ " + b + ")";
            case EQ: return "(" + a + " == " + b + ")";
            case NE: return "(" + a + " != " + b + ")";
            case LT: return "(" + a + " < " + b + ")";
            case GT: return "(" + a + " > " + b + ")";
            case LE: return "(" + a + " <= " + b + ")";
            case GE: return "(" + a + " >= " + b + ")";
            default: throw new IllegalStateException("binary op " + tag);
        }
    }

    String binary(JCBinary b) {
        JCTree.Tag tag = b.getTag();
        if (b.type.constValue() != null && isPrimitive(b.type)) return constant(b.type.constValue(), b.type);
        if (tag == JCTree.Tag.AND) return "(" + expr(b.lhs) + " && " + expr(b.rhs) + ")";
        if (tag == JCTree.Tag.OR) return "(" + expr(b.lhs) + " || " + expr(b.rhs) + ")";
        String l = expr(b.lhs), r = expr(b.rhs);
        boolean needSeq = conflict(fx(b.lhs), fx(b.rhs));
        if (tag == JCTree.Tag.PLUS && isString(b.type)) {
            if (needSeq) return sequenced(Arrays.asList("jstr(" + l + ")", "jstr(" + r + ")"), n -> "jcat(" + n.get(0) + ", " + n.get(1) + ")");
            return "jcat(jstr(" + l + "), jstr(" + r + "))";
        }
        boolean safeDiv = nonZeroLiteral(b.rhs);
        if (needSeq) return sequenced(Arrays.asList(l, r), n -> apply(tag, b.type, n.get(0), n.get(1), safeDiv));
        return apply(tag, b.type, l, r, safeDiv);
    }

    String assign(JCAssign a) {
        JCExpression lhs = TreeInfo.skipParens(a.lhs);
        String r = initExpr(a.rhs, a.lhs.type);
        if (lhs instanceof JCArrayAccess) {
            JCArrayAccess aa = (JCArrayAccess) lhs;
            if (anyConflict(Arrays.asList(aa.indexed, aa.index, a.rhs))) {
                String elem = type(aa.type);
                return sequenced(Arrays.asList(expr(aa.indexed), expr(aa.index), "(" + elem + ")(" + r + ")"),
                    n -> n.get(0) + "[" + n.get(1) + "] = " + n.get(2));
            }
        } else if (lhs instanceof JCFieldAccess && !((JCFieldAccess) lhs).sym.isStatic()) {
            JCFieldAccess fa = (JCFieldAccess) lhs;
            if (conflict(fx(fa.selected), fx(a.rhs))) {
                String t = type(fa.type);
                return sequenced(Arrays.asList(expr(fa.selected), "(" + t + ")(" + r + ")"),
                    n -> n.get(0) + "->" + safe(fa.name.toString()) + " = " + n.get(1));
            }
        }
        return "(" + expr(a.lhs) + " = " + r + ")";
    }

    static JCTree.Tag baseOp(JCTree.Tag asg) {
        switch (asg) {
            case PLUS_ASG: return JCTree.Tag.PLUS;
            case MINUS_ASG: return JCTree.Tag.MINUS;
            case MUL_ASG: return JCTree.Tag.MUL;
            case DIV_ASG: return JCTree.Tag.DIV;
            case MOD_ASG: return JCTree.Tag.MOD;
            case SL_ASG: return JCTree.Tag.SL;
            case SR_ASG: return JCTree.Tag.SR;
            case USR_ASG: return JCTree.Tag.USR;
            case BITAND_ASG: return JCTree.Tag.BITAND;
            case BITOR_ASG: return JCTree.Tag.BITOR;
            case BITXOR_ASG: return JCTree.Tag.BITXOR;
            default: throw new IllegalStateException("assignop " + asg);
        }
    }

    String assignOp(JCAssignOp a) {
        JCTree.Tag op = baseOp(a.getTag());
        JCExpression lhs = TreeInfo.skipParens(a.lhs);
        Type lt = a.lhs.type;
        String r = expr(a.rhs);
        boolean str = isString(lt);
        // Java computes in the binary-promoted type of the operands, then narrows to the target type.
        Type opType = a.operator != null ? a.operator.type.getReturnType() : lt;
        boolean safeDiv = nonZeroLiteral(a.rhs);
        java.util.function.BiFunction<String, String, String> compute = (cur, rhs) ->
            str ? "jcat(jstr(" + cur + "), jstr(" + rhs + "))"
                : convert(lt, opType, apply(op, opType, cur, rhs, safeDiv));
        if (lhs instanceof JCArrayAccess) {
            JCArrayAccess aa = (JCArrayAccess) lhs;
            Fx target = fx(aa);
            if (anyConflict(Arrays.asList(aa.indexed, aa.index)) || conflict(target, fx(a.rhs)) || !target.pure()) {
                StringBuilder sb = new StringBuilder("([&]{ ");
                String arr = tmp("a"), idx = tmp("i"), old = tmp("o"), rv = tmp("r");
                sb.append("auto ").append(arr).append(" = ").append(expr(aa.indexed)).append("; ");
                sb.append("auto ").append(idx).append(" = ").append(expr(aa.index)).append("; ");
                sb.append("auto ").append(old).append(" = ").append(arr).append('[').append(idx).append("]; ");
                sb.append("auto ").append(rv).append(" = ").append(r).append("; ");
                sb.append("return ").append(arr).append('[').append(idx).append("] = ").append(compute.apply(old, rv)).append("; }())");
                return sb.toString();
            }
            String l = expr(a.lhs);
            return "(" + l + " = " + compute.apply(l, r) + ")";
        }
        if (lhs instanceof JCFieldAccess && !((JCFieldAccess) lhs).sym.isStatic()) {
            JCFieldAccess fa = (JCFieldAccess) lhs;
            Fx sel = fx(fa.selected);
            if (!sel.pure() || conflict(fx(fa), fx(a.rhs))) {
                StringBuilder sb = new StringBuilder("([&]{ ");
                String obj = tmp("s"), old = tmp("o"), rv = tmp("r");
                String field = "->" + safe(fa.name.toString());
                sb.append("auto ").append(obj).append(" = ").append(expr(fa.selected)).append("; ");
                sb.append("auto ").append(old).append(" = ").append(obj).append(field).append("; ");
                sb.append("auto ").append(rv).append(" = ").append(r).append("; ");
                sb.append("return ").append(obj).append(field).append(" = ").append(compute.apply(old, rv)).append("; }())");
                return sb.toString();
            }
            String l = expr(a.lhs);
            return "(" + l + " = " + compute.apply(l, r) + ")";
        }
        // plain variable (local, static field or this.field)
        String l = expr(a.lhs);
        if (conflict(fx(a.lhs), fx(a.rhs))) {
            String old = tmp("o"), rv = tmp("r");
            return "([&]{ auto " + old + " = " + l + "; auto " + rv + " = " + r + "; return " + l + " = " + compute.apply(old, rv) + "; }())";
        }
        return "(" + l + " = " + compute.apply(l, r) + ")";
    }
}
