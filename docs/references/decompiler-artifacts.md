# Decompiler artifacts

Vineflower's output compiles to something close to the original, not the same thing. Every artifact
below was found in one of the ports and fixed in its repo; the fix always goes in `tools/fixes.py`
(or a method-scoped repair file like FS's `tools/source_fixes.py`), never in `<id>/src`. Each entry:
the symptom, how to find it, the fix, and where it was first fixed.

Where it was first fixed: Soul of Darkness links go to
[samioan/soul-of-darkness-remastered](https://github.com/samioan/soul-of-darkness-remastered); the
four Prince of Persia repos are local and not pushed, so they are given as `repo@commit:file`
(each was ported in one commit, so that commit is the first fix).

Tools: `j2pk errors` (compile errors by method), `j2pk method C.m --bytecode` (source beside
bytecode), `j2pk narrowing` (narrowing casts and call targets vs the original), `j2pk bisect SEED`
(is a divergence the decompile or the translation), `j2pk bytecode C m`.

## 1. Post-increment read after the increment (`dup_x2`)

- **Symptom:** the oracle diverges in a counter or clock (a script tick, a cutscene timer) by one
  step; the source reads `a[i]` after `a[i]++` where the bytecode kept the old value.
- **Detect:** `j2pk bisect SEED` says decompile bug; `j2pk method C.m --bytecode` shows
  `dup_x2` (array element) or `dup_x1` (field) before the `iadd`/`istore`: the old value stays on
  the stack and is what the next instruction uses.
- **Fix:** a `PATCHES` entry that reads into a local first, e.g.
  `x = a[i]++;` → `x = a[i]; a[i] = (short)(x + 1);` (keep the original narrowing).
- **First fixed:** Soul of Darkness, the script tick
  ([23a92e8](https://github.com/samioan/soul-of-darkness-remastered/commit/23a92e8), `tools/build_reference.py`);
  again in Forgotten Sands' cutscene clock (`pop-fs-remastered@eae3c54:tools/source_fixes.py`).

## 2. Field initializers out of `<clinit>` order

- **Symptom:** a static differs from tick 0, or a `NullPointerException` / wrong table in the
  static initializer. Vineflower folds `<clinit>` into field initializers in declaration order; one
  of them reads a field (often by its qualified name) that the original assigned first.
- **Detect:** oracle divergence at tick 0-1; `j2pk bytecode C "<clinit>"` shows the original
  assignment order.
- **Fix:** `PATCHES`: move the initializer so javac's `<clinit>` order is the original's (an
  interface constant initialised inside another's initializer: keep it where javac puts it).
- **First fixed:** Forgotten Sands (`pop-fs-remastered@eae3c54:tools/build_reference.py`, PATCHES).

## 3. Optimizer-reused local slots

- **Symptom:** many compile errors in one method: a boolean parameter later used as a length, a
  char local later holding a glyph index, `this` or the MIDlet kept in a parameter slot, an int and
  a result sharing a stack slot. The obfuscator/optimizer reused slots across types; Vineflower
  keeps one variable per slot.
- **Detect:** `j2pk errors` shows type errors concentrated in a few methods; the bytecode stores
  different types (`istore`, `astore`) into the same index.
- **Fix:** split the variable from the statement where its new life starts (FS's `SPLITS`: file,
  method header, variable, marker, type), anchored to one method so repeated snippets elsewhere are
  untouched. An int slot holding a 0/1 flag read as a condition becomes `x != 0`.
- **First fixed:** Forgotten Sands, the only one of the ports whose classes went through such an
  optimizer (`pop-fs-remastered@eae3c54:tools/source_fixes.py`, `SPLITS`).

## 4. Single-letter class names clashing with type codes

- **Symptom:** automatic member names collide or are ambiguous: the renamer names same-named
  members `name_typecode` (`a_i` for an int, `a_Ai` for an int[]), and a class called `i`, `b`, `c`...
  gives the same code as the primitive.
- **Detect:** `j2pk reference` fails in the renamer, or two renamed members get the same name.
- **Fix:** `port.json` `"typecode_class_prefix": "L"` (class types are then `a_Li`, never `a_i`).
- **First fixed:** Forgotten Sands, whose classes are named like primitive codes
  (`pop-fs-remastered@eae3c54:tools/build_reference.py`, `type_code`); a kit option since the j2pk
  move (kit `3e6aac4`).

## 5. `boolean-as-int`

- **Symptom:** an int flag stored straight into a boolean field, or a boolean read as an int, does
  not compile, or compiles with a `? 1 : 0` that adds instructions.
- **Detect:** `j2pk errors` (`incompatible types: int cannot be converted to boolean`); the bytecode
  stores `iconst_0/1` or an int with `putfield Z`.
- **Fix:** keep Vineflower's `--boolean-as-int=0` (the kit default) and repair the few sites with a
  method-scoped patch: `flag = x != 0`.
- **First fixed:** Forgotten Sands' touch handling (`pop-fs-remastered@eae3c54:tools/source_fixes.py`);
  Soul of Darkness had the read side in `Game.updateCamera` (local 3 an int flag,
  [23a92e8](https://github.com/samioan/soul-of-darkness-remastered/commit/23a92e8)).

## 6. Nested arrays built through `Object[]`

- **Symptom:** the source compiles and the oracle passes, but the translation fails or crashes: the
  resource loader builds `byte[][]`, `short[][]` through Java's covariant `Object[]` and fills them
  element by element. The C++ arrays are typed.
- **Detect:** J2Cpp error or a native crash in the loader; the source has `(Object[])(new byte[n][])`.
- **Fix:** a desktop patch (`tools/port_patches.py`) that writes the same loop once per element
  type. It is a translation limit, not a decompile bug, so it does not go in `fixes.py`.
- **First fixed:** Forgotten Sands (`pop-fs-remastered@eae3c54:tools/port_patches.py`, `_NESTED_OLD`).

## 7. A rename that breaks an override family

- **Symptom:** a method stops being called (the oracle diverges at the first virtual call), or javac
  rejects a subclass method that has an inherited method's parameters but another return type.
  Renaming one member of an override chain without the others breaks the override.
- **Detect:** `j2pk bisect SEED` names the first missing call; `j2pk outline` on the subclasses.
- **Fix:** none per game any more: the kit renamer renames whole override groups (every class in the
  chain with the same name and descriptor takes the new name, up and down, base classes first).
  If it happens again, it is a kit bug (`kit/j2pk/reference.py`, `auto_names`).
- **First fixed:** Warrior Within (`pop-ww-remastered@7c0bed6:tools/build_reference.py`, override
  groups), carried into Forgotten Sands and the kit.

## 8. A widen the original truncates (the reverse case)

- **Symptom:** `j2pk narrowing` reports a method whose ORIGINAL has more `i2b`/`i2s` than the rebuilt
  source: the decompiler typed a local int where the bytecode narrows it.
- **Detect:** `j2pk narrowing`, a finding like `Game.c(I)I: original {'i2b': 1, 'i2s': 2} rebuilt {'i2s': 2}`.
- **Fix:** cast at the store the bytecode narrows (`PATCHES`), or, when the value provably never
  leaves the narrow range, accept it in `<id>/docs/narrowing_accepted.txt` with the reason. Never
  `WIDEN` blindly: a WIDEN is right only when the bytecode has no narrowing instruction.
- **First seen:** The Two Thrones, accepted as equivalent (`pop-tt-remastered@1ec0178:tt/docs/narrowing_accepted.txt`).

The usual direction (a narrow local the bytecode treats as int) is `WIDEN`; first fixed in Soul of
Darkness ([d01a5fd](https://github.com/samioan/soul-of-darkness-remastered/commit/d01a5fd)), and in
every PoP port since (Sands of Time's module loop counter, `pop-sot-remastered@e381d07`).

## 9. Missing `throws`

- **Symptom:** `unreported exception X; must be caught or declared to be thrown`. The bytecode
  declares no exceptions; Java source needs the checked one spelled out.
- **Fix:** `PATCHES`/method patch adding `throws X` to the method header. Behaviour is unchanged
  (checked exceptions are a compile-time rule).
- **First fixed:** Forgotten Sands (`pop-fs-remastered@eae3c54:tools/source_fixes.py`).

## 10. A cast the bytecode does not have (loader results, unboxing)

- **Symptom:** a `ClassCastException` in the oracle, a compile error, or `j2pk narrowing` call
  differences. Two shapes:
  - a slot holding packed bytes and then the decoded array of any type: Vineflower inserts casts the
    original never made;
  - `checkcast Integer; invokevirtual intValue` printed as auto-unboxing, which CLDC source cannot
    contain.
- **Fix:** remove the cast or split the slot (3); make `.intValue()` explicit for unboxing.
- **First fixed:** the decoder slot in Forgotten Sands (`pop-fs-remastered@eae3c54:tools/source_fixes.py`);
  unboxing in Soul of Darkness's `Actor.a(Object)` ([d01a5fd](https://github.com/samioan/soul-of-darkness-remastered/commit/d01a5fd))
  and The Two Thrones' `SoundQueue.run` (`pop-tt-remastered@1ec0178:tools/build_reference.py`, now `tools/fixes.py`).

## 11. A narrow local fed constants that do not fit

- **Symptom:** an oracle divergence in gameplay, a value that is 0 (or wrapped) where the original
  has a speed or offset; `j2pk narrowing` is clean because javac folds the cast constant and emits
  no `i2b`.
- **Bytecode:** one int slot (or a stack value at a shared `putfield`) gets `iconst_0` on one path
  and `sipush 3072` on another, with no narrowing anywhere. Vineflower types it `byte` from the
  `iconst_0` and writes `var = c ? (byte)-3072 : (byte)3072`, which is 0.
- **Detect:** `j2pk narrowing` reports `constant cast (byte)3072 folds to another value`; at run
  time `j2pk bisect SEED --tick T --watch Class.field` names the method and bytecode index of the
  first differing write.
- **Fix:** `METHOD_PATCHES`: widen the local to int and drop the casts. `j2pk narrowing --fix` used
  to "fix" the count by casting such constants (`(byte)(c ? 3072 : -3072)` to
  `c ? (byte)3072 : (byte)-3072`), which keeps the wrong value; it now casts only constants that fit.
- **First fixed:** Assassin's Creed II `d.d` (the player's horizontal speed) and Assassin's Creed III
  `s.ao` (`tools/fixes.py` in both repos).

## 12. A forward reference to a constant of the same class

- **Symptom:** the oracle differs at tick 0 in one static: `o.d` is 63 in the original, 168 in the
  port.
- **Bytecode:** `<clinit>` reads `getstatic i` before it assigns `i` (the class file has no
  ConstantValue attributes, so `i` is still 0 there): `d = i + 63` is 63. The source declares
  `int d = o.i + 63;` above `int i = 105;`, a constant expression javac and J2Cpp fold to 168.
- **Detect:** a static initializer that names a later static of its own class qualified (`o.i`):
  the oracle's tick 0, or a scan of `<id>/src` for `C.x` before `x`'s declaration.
- **Fix:** `PATCHES`: the value the bytecode computes (`int d = 63;`).
- **First fixed:** Asphalt 6 `o.d` (`asphalt6-remastered` `tools/fixes.py`).

## Also: overloads chosen differently

A byte or short argument makes Java pick another overload than the bytecode's `invokevirtual`
target (SoD's two save writers `a(byte[],int,int)` and `a(byte[],int,short)`: the decompiled call
clobbered the next byte, found by the oracle at save offset 805,
[23a92e8](https://github.com/samioan/soul-of-darkness-remastered/commit/23a92e8)). `j2pk narrowing`
lists the call-target differences; fix with `OVERLOADS` (regex, cast the argument).

## Automatic (kit, no per-game entry)

Found on the first Glu Mobile JAR (Blood+: an optimizer that reuses local slots and folds
always-null fields, 100+ compile errors) and by running every JAR in `pop roms` through `j2pk new` +
`j2pk reference`: with these, all of them (GoW: Betrayal S8000, both Ratchet & Clank builds, the
three TES Travels games) compile with no hand-written fix. Each is the same program by construction.

| Artifact | Where it is handled |
|---|---|
| 3. Optimizer-reused local slots | `port.json` `split_locals` (template default): `kit/java/PrepareClasses.java` splits each slot into one slot per web of reaching stores before Vineflower runs |
| `null.m(...)`: a call or field access on `aconst_null` | the same pass inserts `checkcast Owner` (always succeeds on null) |
| `new T;` ... `v.<init>(...)` ("Unable to resugar constructor") around a lazy init | `reference.resugar_constructors` |
| a field named like a class used statically (`g.a()` read as the field `g`) | `auto_names`: the field takes its type code |
| classes in several packages (named + default; same simple name twice) | `flat_names` + PrepareClasses `--map`: all into the default package (TES Oblivion, Stormhold, Dawnstar JARs) |
| `int[] v = new byte[]{..}; v = new int[]{..}`: unstored arrays merged into one variable | `reference.split_dead_arrays` (God of War: Betrayal S8000 JAR) |
| a method left as a "Couldn't be decompiled" stub (it compiles and does nothing) | `reference` fails on it; Vineflower runs with `vineflower_heap` "auto" (70% of RAM: a 26 KB GoW method split into 166 webs needed ~10 GB); if it still fails, that one method is re-prepared unsplit |
| 9. Missing `throws` | `reference.add_throws`, from javac's errors, repeated for callers |
| narrowing count findings (WIDEN, conditional casts, locals assigned to each other) | `j2pk narrowing --fix --write` |
| `i2b` before `bastore` (and `i2s`/`i2c` before `sastore`/`castore`), and a narrowing of a value that already fits (`baload; i2s`, `i2b; i2b`) | not counted by `j2pk narrowing`: no-ops old compilers emit and javac does not |

Left for a person, by design: an `int` passed to a `byte`/`short` parameter with no narrowing
(the JVM allows it, Java source needs a cast); equivalent only if the value stays in range, so
`j2pk narrowing --fix` lists it under "by hand" (accept with the range as the reason).
