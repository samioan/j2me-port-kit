"""j2pk <command> [args]   (run from a game repo; the repo is found by its port.json)

  new DIR --jar J --id X --title T --screen WxH
                            a new port repository from a JAR (anywhere; see j2pk new --help)
  skills                    install the kit's Claude skills (skills/) into ~/.claude/skills
  bootstrap                 provision Vineflower and the MIDP API stubs (shared cache), check Java
  reference [--jar PATH]    extract, decompile, rename, apply tools/fixes.py, compile-check
  narrowing                 narrowing casts and call targets vs the original; new findings only
  translate [--vanilla]     apply tools/port_patches.py + port_java, translate to <id>/port/gen
  build [Debug|Release]     the native build and its tests (<id>/port/build.bat)
  android [--release] [--install] [--with-jar]
                            the Android APK (<id>/android, Gradle + NDK; see j2pk android --help)
  desktop [--package] [--run]  the Linux or macOS build (SDL2; on Windows inside WSL; j2pk desktop --help)
  vita [--with-jar]         the PS Vita VPK (VitaSDK; on Windows inside WSL; j2pk vita --help)
  oracle [--seeds ..|--smoke]  original class files vs the Release checker, tick by tick (seeds in parallel)
  verify [--stages ..]      every gate, one line each (logs in <id>/analysis/logs)
  status                    PORT_STATUS phase, next TODO, gate results, kit behind or not
  errors [--lines]          the last compile check's errors grouped by method
  method C.name [--bytecode]  one method of the renamed source (C:LINE also), with its errors
  bisect SEED [--ticks N]   decompile bug or translation bug? first differing tick and call
  sync [--check]            template drift since j2pk new (--check reports, sync applies safe updates)
  docs [--check]            fill the <!-- j2pk:NAME --> sections of the .md files from docs.json + evidence
  patches [--check]         port_patches.py counts against <id>/src, fixes.py applied (under 1 s)
  hook EVENT                Claude Code hooks (post-edit, post-shell; .claude/settings.json)
  bytecode CLASS [METHOD]   original bytecode of a class (or one method)
  outline CLASS [--big N | --calls NAME]
  config                    print the resolved configuration
  ui [--once]               terminal menu: every port's gates, run one with a key, read its log
  dashboard [--port N]      local web page: every port's kit version, phase and gates; run buttons
"""
import subprocess
import sys

from . import config


def main(argv=None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    if not argv or argv[0] in ("help", "-h", "--help"):
        print(__doc__)
        return 0
    cmd, rest = argv[0], argv[1:]
    if cmd == "new":
        from . import new
        return new.main(None, rest)
    if cmd == "skills":
        import shutil
        from pathlib import Path
        dest = Path.home() / ".claude" / "skills"
        for skill in sorted((config.KIT / "skills").iterdir()):
            if (skill / "SKILL.md").is_file():
                shutil.copytree(skill, dest / skill.name, dirs_exist_ok=True)
                print(f"installed {dest / skill.name}")
        return 0
    if cmd == "ui":
        from . import ui
        return ui.main(None, rest)
    if cmd == "hook":
        from . import hook
        return hook.main(None, rest)
    if cmd == "dashboard":
        from . import dashboard
        return dashboard.main(None, rest)
    port = config.load()
    if cmd == "bootstrap":
        from . import javatools
        javatools.bootstrap(port.root)
        return 0
    if cmd == "config":
        for k in sorted({**config.DEFAULTS, **port.data}):
            print(f"{k:22s} {getattr(port, k)!r}")
        print(f"{'root':22s} {port.root}")
        return 0
    if cmd == "build":
        cfg = rest[0] if rest else "Debug"
        return subprocess.run(["cmd", "/c", str(port.game / "port" / "build.bat"), cfg]).returncode
    modules = {"reference": "reference", "narrowing": "narrowing", "translate": "translate", "oracle": "oracle",
               "verify": "verify", "bytecode": "bytecode", "outline": "outline", "status": "status",
               "errors": "errors", "method": "method", "bisect": "bisect", "sync": "sync", "docs": "docs",
               "patches": "patches", "android": "android",
               "desktop": "desktop", "vita": "vita"}
    if cmd not in modules:
        print(f"unknown command {cmd!r}\n{__doc__}")
        return 2
    import importlib
    mod = importlib.import_module(f"j2pk.{modules[cmd]}")
    return mod.main(port, rest) or 0
