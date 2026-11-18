"""j2pk bytecode <class> [method substring]: the original bytecode (javap -c -p -s) of one class,
saved to <id>/analysis/<class>.bytecode.txt; with a method substring, prints only that method."""
import subprocess

from . import javatools


def main(port, argv) -> int:
    if not argv:
        print(__doc__)
        return 2
    cls = argv[0]
    out = subprocess.check_output([str(javatools.jdk_tool("javap")), "-c", "-p", "-s", "-classpath",
                                   str(port.extracted), cls], text=True)
    port.analysis.mkdir(exist_ok=True)
    dest = port.analysis / (cls.replace("/", "_") + ".bytecode.txt")
    dest.write_text(out, encoding="utf-8")
    if len(argv) > 1:
        lines, on = [], False
        for line in out.splitlines():
            if not line.startswith("    ") and line.strip():
                on = argv[1] in line
            if on:
                lines.append(line)
        print("\n".join(lines) if lines else f"no method matching {argv[1]!r}")
    else:
        print(dest)
    return 0
