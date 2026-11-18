"""j2pk dashboard [--port 8765] [--no-browser]: a local page over every port next to the kit.

Shows each port's kit version (and whether it is behind this kit), PORT_STATUS.md phase, and every
gate's last result from evidence.json. Run buttons start the same `j2pk verify --stages ...` that
`j2pk ui` runs; the page shows the run's output and the log being written while it runs.
Stdlib only; listens on 127.0.0.1 and refuses requests from other sites (Host and X-J2PK checks).
"""
import argparse
import json
import subprocess
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

from . import ports as P

RUNNABLE = set(P.GATES) | {"all"}
JOBS = {}          # port key -> Job
LOCK = threading.Lock()


class Job:
    def __init__(self, port, gate):
        self.port, self.gate, self.lines, self.rc, self.started = port, gate, [], None, time.time()
        self.cmd = ["j2pk", *P.stage_args(gate)]
        self.proc = subprocess.Popen(P.j2pk_cmd(port, P.stage_args(gate)), cwd=port.root, env=P.run_env(port),
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                     encoding="utf-8", errors="replace")
        threading.Thread(target=self._pump, daemon=True).start()

    def _pump(self):
        for line in self.proc.stdout:
            self.lines.append(line.rstrip("\n"))
        self.rc = self.proc.wait()

    def view(self):
        out = {"gate": self.gate, "cmd": " ".join(self.cmd), "running": self.rc is None, "rc": self.rc,
               "seconds": round(time.time() - self.started, 1), "output": self.lines[-200:], "log": "", "tail": []}
        if self.rc is None:  # the stage log verify is writing now: the newest log in the logs folder
            logs = self.port.analysis / "logs"
            newest = max(logs.glob("*.log"), key=lambda p: p.stat().st_mtime, default=None)
            if newest and newest.stat().st_mtime >= self.started - 1:
                out["log"] = newest.name
                out["tail"] = newest.read_text(encoding="utf-8", errors="replace").splitlines()[-25:]
        return out


def key(port):
    return port.root.name


def port_view(port):
    kv, st = P.kit_version(port), P.status(port.root)
    gates = []
    for g in P.gates(port):
        gates.append({**g, "log": g["log"].name if g["log"] else None})
    job = JOBS.get(key(port))
    return {"key": key(port), "id": port.id, "title": port.title, "root": str(port.root), "kit": kv,
            "status": st, "gates": gates, "running": bool(job and job.rc is None)}


def find(ports, k):
    return next((p for p in ports if key(p) == k), None)


class Handler(BaseHTTPRequestHandler):
    ports = []

    def log_message(self, *a):
        pass

    def _send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else (json.dumps(body) if ctype == "application/json" else body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _local(self):
        host = (self.headers.get("Host") or "").split(":")[0]
        return host in ("127.0.0.1", "localhost")

    def do_GET(self):
        if not self._local():
            return self._send(403, {"error": "local only"})
        u = urlparse(self.path)
        q = {k: v[0] for k, v in parse_qs(u.query).items()}
        if u.path == "/":
            return self._send(200, PAGE, "text/html")
        if u.path == "/api/ports":
            Handler.ports = P.discover(P.current_root())
            return self._send(200, {"kit": P.git_head(P.KIT), "ports": [port_view(p) for p in Handler.ports]})
        port = find(Handler.ports, q.get("port", ""))
        if port is None:
            return self._send(404, {"error": "unknown port"})
        if u.path == "/api/job":
            job = JOBS.get(key(port))
            return self._send(200, job.view() if job else {})
        if u.path == "/api/log":
            name = q.get("name", "")
            logs = (port.analysis / "logs").resolve()
            path = (logs / name).resolve()
            if path.parent != logs or path.suffix != ".log" or not path.is_file():
                return self._send(404, {"error": "no such log"})
            return self._send(200, {"name": name, "text": path.read_text(encoding="utf-8", errors="replace")})
        return self._send(404, {"error": "not found"})

    def do_POST(self):
        if not self._local() or self.headers.get("X-J2PK") != "1":
            return self._send(403, {"error": "local page only"})
        u = urlparse(self.path)
        if u.path != "/api/run":
            return self._send(404, {"error": "not found"})
        try:
            body = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0)) or b"{}")
        except ValueError:
            return self._send(400, {"error": "bad json"})
        port, gate = find(Handler.ports, body.get("port", "")), body.get("gate", "")
        if port is None or gate not in RUNNABLE:
            return self._send(400, {"error": "unknown port or gate"})
        with LOCK:
            job = JOBS.get(key(port))
            if job and job.rc is None:
                return self._send(409, {"error": f"already running: {job.gate}"})
            JOBS[key(port)] = Job(port, gate)
        return self._send(200, {"started": gate})


def main(_port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk dashboard")
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--no-browser", action="store_true")
    a = ap.parse_args(argv)
    Handler.ports = P.discover(P.current_root())
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    url = f"http://127.0.0.1:{a.port}/"
    print(f"dashboard: {url}  ({len(Handler.ports)} port(s); Ctrl+C stops)", flush=True)
    if not a.no_browser:
        webbrowser.open(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


PAGE = (Path(__file__).with_name("dashboard.html")).read_text(encoding="utf-8")
