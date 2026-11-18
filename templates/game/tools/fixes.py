"""Decompiler-artifact fixes for @@TITLE@@, applied by `j2pk reference` after renaming.

Each entry asserts its match count and carries its bytecode evidence (`j2pk bytecode CLASS METHOD`);
see kit/j2pk/reference.py for the forms. `j2pk reference` (compile errors), `j2pk narrowing` and
`j2pk oracle` are what find them; kit/docs/PLAYBOOK.md lists the usual artifacts and their fixes.
"""

# (file, old, new): exact text, must match once.
PATCHES: list[tuple[str, str, str]] = [
]

# (file, first line of the method, declaration): a byte/short/char local the bytecode treats as int.
WIDEN: list[tuple[str, str, str]] = [
]

# (file, regex, replacement, count): calls Java would resolve to another overload than the bytecode.
OVERLOADS: list[tuple[str, str, str, int]] = [
]

# (file, count): (short)(c ? K1 : K2) -> c ? (short)K1 : (short)K2, where the bytecode stores the
# constants directly.
COND_CASTS: list[tuple[str, int]] = [
]

# (file, first line of the method, old, new): exact text, once inside that method.
# `j2pk narrowing --fix --write` adds WIDEN and METHOD_PATCHES entries with their evidence.
METHOD_PATCHES: list[tuple[str, str, str, str]] = [
]
