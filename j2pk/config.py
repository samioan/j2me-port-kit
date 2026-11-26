"""A port's configuration: port.json at the game repo's root.

Required keys: id, title, jar, sha256.  Optional keys and their defaults are in DEFAULTS.
Paths are derived from the repo root and the id, the layout every port shares:

    <root>/port.json
    <root>/roms/<jar>                  the player's JAR (ignored by git)
    <root>/<id>/extracted|decompiled|src|analysis|docs|port
    <root>/tools/fixes.py              asserting decompiler fixes (PATCHES, WIDEN, ...)
    <root>/tools/port_patches.py       desktop patches (PORT_PATCHES)
    <root>/tools/port_java/            port classes added before translation
    <root>/tools/scenarios.py          the oracle's system properties and key scripts
    <root>/tools/oracle/               optional OracleHooks.java and adapter overrides
    <root>/kit/                        this kit (a submodule)
"""
import json
import os
from dataclasses import dataclass, field
from pathlib import Path

KIT = Path(__file__).resolve().parent.parent

DEFAULTS = {
    "package": "",                      # package of the game's classes ("" = default package)
    "emit": [],                         # classes J2Cpp translates (port_java classes are added)
    "native_stubs": ["PortNative"],     # port_java classes implemented in C++, never translated
    "extracted_marker": None,           # a file that shows the JAR is extracted (default: any .class)
    "decompiler": "vineflower",         # "vineflower" or "sporeflower" (j2pk reference; docs/PLAYBOOK.md section 1)
    "vineflower_opts": [],              # extra Vineflower options for the renamed decompile
    "vineflower_heap": "auto",          # -Xmx for Vineflower ("auto": 70% of RAM; huge split methods need GBs)
    "typecode_class_prefix": "",        # "L" when class names collide with primitive codes (i, b, c...)
    "split_locals": False,              # split optimizer-reused local slots before decompiling (java/PrepareClasses.java)
    "flatten_packages": True,           # a JAR with classes in several packages: all into the default package
    "javac_opts": [],                   # extra javac options for the compile check
    "stubs": ["cldcapi11.jar", "midpapi20.jar", "nokiaui.jar"],
    "base_width": 0,
    "wide_width": 0,                    # the wide width the gates check (replay)
    "exe": None,                        # the game's executable name (default: the id); the checker is <exe>_check
    "launcher": None,                   # the launcher's executable name (required by the build)
    "oracle": {},                       # EngineOracle's game description (kit/oracle/EngineOracle.java)
    "lazy_init": [],                    # classes whose static initializer only works at first use (it reads
                                        # state the game sets up later): not run at start on either side, not
                                        # in the fingerprint's statics; J2Cpp runs it on entering a constructor
                                        # or static method (their statics must be private to the class)
    "late_init": [],                    # classes whose static initializer reads what the MIDlet's startApp set
                                        # up (strings the canvas constructor loads): run right after startApp
                                        # (and showNotify) on both sides, where the oracle initializes
                                        # oracle.classes, and fingerprinted as usual; J2Cpp also runs it on
                                        # entering a constructor or static method, should startApp reach it
}

ORACLE_KEYS = {"classes", "object_classes", "midlet", "canvas", "state", "pointer", "stop_on_destroy", "threads", "show_notify", "ignore", "walk_canvas_objects", "input", "frame_ms", "audio"}


@dataclass
class Port:
    root: Path
    data: dict = field(default_factory=dict)

    def __getattr__(self, key):
        d = self.__dict__.get("data", {})
        if key in d:
            return d[key]
        if key in DEFAULTS:
            return DEFAULTS[key]
        raise AttributeError(key)

    # ---- layout
    @property
    def game(self) -> Path:
        return self.root / self.id

    @property
    def extracted(self) -> Path:
        return self.game / "extracted"

    @property
    def src(self) -> Path:
        return self.game / "src"

    @property
    def decompiled(self) -> Path:
        return self.game / "decompiled"

    @property
    def analysis(self) -> Path:
        return self.game / "analysis"

    @property
    def docs(self) -> Path:
        return self.game / "docs"

    @property
    def gen(self) -> Path:
        return self.game / "port" / "gen"

    @property
    def jar_path(self) -> Path:
        return self.root / "roms" / self.jar

    @property
    def tools(self) -> Path:
        return self.root / "tools"

    @property
    def checker(self) -> Path:
        name = f"{self.exe or self.id}_check.exe"
        return self.game / "port" / "build" / "Release" / name

    @property
    def logs(self) -> Path:
        p = self.analysis / "logs"
        p.mkdir(parents=True, exist_ok=True)
        return p


def find_root(start: Path | None = None) -> Path:
    """The game repo: $J2PK_REPO, else the first directory with port.json from `start` (cwd) up,
    else the kit's parent (the kit is a submodule at <repo>/kit)."""
    env = os.environ.get("J2PK_REPO")
    if env:
        return Path(env).resolve()
    p = (start or Path.cwd()).resolve()
    for d in [p, *p.parents]:
        if (d / "port.json").is_file():
            return d
    if (KIT.parent / "port.json").is_file():
        return KIT.parent
    raise SystemExit("no port.json found (run inside a game repo, or set J2PK_REPO)")


def load(root: Path | None = None) -> Port:
    root = root or find_root()
    data = json.loads((root / "port.json").read_text(encoding="utf-8"))
    for key in ("id", "title", "jar", "sha256"):
        if key not in data:
            raise SystemExit(f"port.json: missing {key!r}")
    unknown = set(data) - set(DEFAULTS) - {"id", "title", "jar", "sha256", "build", "$comment"}
    if unknown:
        raise SystemExit(f"port.json: unknown key(s) {sorted(unknown)}")
    bad = set(data.get("oracle", {})) - ORACLE_KEYS
    if bad:
        raise SystemExit(f"port.json: unknown oracle key(s) {sorted(bad)}")
    if data.get("decompiler", "vineflower") not in ("vineflower", "sporeflower"):
        raise SystemExit(f"port.json: decompiler is \"vineflower\" or \"sporeflower\", not {data['decompiler']!r}")
    lazy = set(data.get("lazy_init") or [])
    if lazy and data.get("oracle", {}).get("classes"):
        # the oracle initializes and fingerprints oracle.classes up front: never the lazy ones
        data["oracle"] = {**data["oracle"], "classes": [c for c in data["oracle"]["classes"] if c not in lazy]}
    return Port(root=root, data=data)


def game_module(port: Port, name: str):
    """Import tools/<name>.py of the game repo (None if it does not exist)."""
    import importlib.util
    import sys
    path = port.tools / f"{name}.py"
    if not path.exists():
        return None
    if str(port.tools) not in sys.path:
        sys.path.insert(0, str(port.tools))
    spec = importlib.util.spec_from_file_location(f"game_{name}", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod
