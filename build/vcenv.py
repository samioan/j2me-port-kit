"""Cache what vcvarsall.bat x64 adds to the environment (it costs about 1.7 s per build).

usage: python vcenv.py VCVARSALL OUT.bat      (run by vcvars.bat in the caller's environment)

Runs vcvarsall once, keeps only the variables it added or changed, and writes OUT.bat, which sets
them again, for each of the last four PATHs (kept in OUT.json; Git Bash, PowerShell and cmd differ).
OUT.bat refuses (exit 1, nothing set) when PATH is none of those or the compiler it points to is
gone (Visual Studio updated), and vcvars.bat then makes a new one.
Set J2PK_NO_VCCACHE=1 to skip the cache.
"""
import os
import subprocess
import sys
from pathlib import Path


def esc(s: str) -> str:
    return s.replace("%", "%%")


def main() -> int:
    vcvarsall, out = sys.argv[1], Path(sys.argv[2])
    r = subprocess.run(f'cmd /d /c ""{vcvarsall}" x64 >nul && set"', capture_output=True, text=True,
                       errors="replace", shell=False)
    if r.returncode != 0:
        return 1
    before = {k.upper(): v for k, v in os.environ.items()}
    after = {}
    for line in r.stdout.splitlines():
        k, sep, v = line.partition("=")
        if sep and k:
            after[k] = v
    changed = {k: v for k, v in after.items() if before.get(k.upper()) != v and not k.upper().startswith("J2PK_")}
    tools = changed.get("VCToolsInstallDir")
    if not tools or "PATH" not in {k.upper() for k in changed}:
        return 1
    import json
    side = out.with_suffix(".json")  # the last few PATHs (Git Bash, PowerShell, cmd differ) and their sets
    try:
        entries = [e for e in json.loads(side.read_text(encoding="utf-8")) if e["path"] != os.environ.get("PATH", "")]
    except (OSError, ValueError, KeyError, TypeError):
        entries = []
    entries = [{"path": os.environ.get("PATH", ""), "vars": changed}] + entries[:3]
    side.write_text(json.dumps(entries), encoding="utf-8")
    lines = ["@rem Written by kit/build/vcenv.py: the Visual Studio x64 environment for each recent PATH."]
    for i, e in enumerate(entries):
        lines.append(f'@if "%PATH%"=="{esc(e["path"])}" goto :env{i}')
    lines.append("@exit /b 1")
    for i, e in enumerate(entries):
        cl = Path(e["vars"].get("VCToolsInstallDir", "")) / "bin" / "Hostx64" / "x64" / "cl.exe"
        lines += [f":env{i}", f'@if not exist "{esc(str(cl))}" exit /b 1']
        lines += [f'@set "{k}={esc(v)}"' for k, v in sorted(e["vars"].items())]
        lines.append("@exit /b 0")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\r\n".join(lines) + "\r\n", encoding="mbcs" if os.name == "nt" else "utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
