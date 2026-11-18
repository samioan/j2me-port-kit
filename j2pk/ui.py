"""j2pk ui [--once]: a terminal menu over the ports next to the kit.

Each gate shows its last result, time, when it ran and its last line (from evidence.json).
Keys: 1-9 run that gate (j2pk verify --stages G), a run all gates, l then 1-9 show a gate's log,
f show the first failed gate's log, o open the last shown log in the editor, p pick a port,
r refresh, q quit.  Without a console (piped stdin, e.g. a Claude Code session) it reads one
command per line instead ("3", "l 3", "f", "p 2", "q").  --once prints the table and exits.
"""
import os
import shutil
import subprocess
import sys

from . import ports as P

try:
    import msvcrt
except ImportError:  # not Windows: line mode only
    msvcrt = None

TTY = sys.stdin.isatty() and sys.stdout.isatty() and msvcrt is not None
if TTY:
    os.system("")  # turns on ANSI escapes in the Windows console
GREEN, RED, DIM, BOLD, OFF = ("\x1b[32m", "\x1b[31m", "\x1b[2m", "\x1b[1m", "\x1b[0m") if TTY else ("",) * 5


def color(state):
    return {"ok": GREEN, "FAIL": RED}.get(state, DIM) + f"{state:5s}" + OFF


def render(ports, i):
    port = ports[i]
    width = shutil.get_terminal_size((120, 30)).columns
    kv, st = P.kit_version(port), P.status(port.root)
    print(f"{BOLD}j2pk ui{OFF}  [{i + 1}/{len(ports)}] {port.title} ({port.id})  {DIM}{port.root}{OFF}")
    sync = "" if kv["current"] or kv["port"].startswith("(") else f"  {RED}{kv['behind'] if kv['behind'] is not None else '?'} commit(s) behind the kit ({kv['kit']}){OFF}"
    print(f"kit {kv['port']}{sync}")
    if st["file"]:
        print(f"phase {st['done']}/{st['total']}: {st['phase'] or 'all done'}"
              + (f"   next TODO ({st['todos']}): {st['todo']}" if st["todo"] else ""))
    else:
        print(f"{DIM}no PORT_STATUS.md{OFF}")
    print(f"\n {'':3s}{'gate':11s}{'result':6s}{'time':>8s}  {'when':17s} last line")
    rows = P.gates(port)
    for k, g in enumerate(rows, 1):
        secs = f"{g['seconds']:.1f}s" if g["seconds"] is not None else ""
        runs = f" ({g['runs']} runs)" if g["runs"] > 1 else ""
        line = f" {k:<3d}{g['name']:11s}{color(g['state'])} {secs:>8s}  {g['when']:17s} "
        print(line + (g["last"] + runs)[:max(10, width - 48)])
    keys = "1-9 run  a all  l<n> log  f failed log  o open log  p port  r refresh  q quit"
    print(f"\n{DIM}{keys}{OFF}")
    return rows


def show_log(log, lines=40):
    if not log or not log.exists():
        print("no log for that gate yet")
        return None
    text = log.read_text(encoding="utf-8", errors="replace").splitlines()
    print(f"{BOLD}{log}{OFF}  (last {min(lines, len(text))} of {len(text)} lines)")
    for line in text[-lines:]:
        print("  " + line)
    return log


def run_gate(port, gate):
    cmd = P.j2pk_cmd(port, P.stage_args(gate))
    print(f"{BOLD}> j2pk {' '.join(P.stage_args(gate))}{OFF}  in {port.root}")
    rc = subprocess.run(cmd, cwd=port.root, env=P.run_env(port)).returncode
    print(f"exit {rc}")


def read_cmd(prompt="> "):
    """One command: a key (console) or a line (piped). None at end of input."""
    if TTY:
        print(prompt, end="", flush=True)
        ch = msvcrt.getwch()
        if ch in ("\x00", "\xe0"):  # function/arrow key prefix
            msvcrt.getwch()
            return ""
        if ch == "\x03":
            raise KeyboardInterrupt
        print(ch)
        if ch in "lp":  # wants a number next
            print(f"{ch} which? ", end="", flush=True)
            n = msvcrt.getwch()
            print(n)
            return ch + n
        return ch
    try:
        line = input(prompt)
    except EOFError:
        return None
    return line.replace(" ", "").strip().lower()


def pause():
    if TTY:
        print(f"{DIM}any key: back{OFF}", end="", flush=True)
        msvcrt.getwch()


def main(_port, argv) -> int:
    if argv and argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    ports = P.discover(P.current_root())
    if not ports:
        print("no ports found (a folder with port.json next to the kit)")
        return 1
    i, last_log = 0, None
    if "--once" in argv:
        render(ports, i)
        return 0
    redraw = True
    while True:
        if TTY:
            os.system("cls")
        if TTY or redraw:
            rows = render(ports, i)
        redraw = False
        try:
            cmd = read_cmd()
        except KeyboardInterrupt:
            return 0
        if cmd is None or cmd == "q":
            return 0
        if not cmd or cmd == "r":
            redraw = True
            continue
        if cmd.isdigit() and 1 <= int(cmd) <= len(rows):
            run_gate(ports[i], rows[int(cmd) - 1]["name"])
            redraw = True
        elif cmd == "a":
            run_gate(ports[i], "all")
            redraw = True
        elif cmd[0] == "l" and cmd[1:].isdigit() and 1 <= int(cmd[1:]) <= len(rows):
            last_log = show_log(rows[int(cmd[1:]) - 1]["log"]) or last_log
        elif cmd == "f":
            failed = [g for g in rows if g["state"] == "FAIL"]
            if failed:
                last_log = show_log(failed[0]["log"]) or last_log
            else:
                print("no failed gate")
        elif cmd == "o":
            if last_log:
                os.startfile(str(last_log)) if hasattr(os, "startfile") else print(last_log)
            else:
                print("show a log first (l<n> or f)")
        elif cmd[0] == "p":
            if cmd[1:].isdigit() and 1 <= int(cmd[1:]) <= len(ports):
                i, redraw = int(cmd[1:]) - 1, True
            else:
                for k, p in enumerate(ports, 1):
                    print(f" {k}  {p.title} ({p.id})  {p.root}")
        else:
            print(f"unknown command {cmd!r}")
        pause()
