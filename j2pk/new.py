"""j2pk new: a new port repository from a J2ME JAR, ready for `j2pk reference`.

    j2pk new DIR --jar GAME.jar --id xx --title "Game Title" --screen 240x320
             [--short GameShort] [--exe name] [--owner github-user] [--platform NokiaN73]
             [--kit-url URL] [--no-git]

Reads the JAR: its SHA-256, the manifest (MIDlet-Name, -Version, -Vendor, MIDlet-1's class), every
class's superclass and interfaces (the canvas is the class extending Canvas/FullCanvas/GameCanvas)
and the resource files. Renders kit/templates/game into DIR (placeholders @@KEY@@, "__ID__" in
paths), copies the JAR to DIR/roms/, draws neutral placeholder launcher art (title text, no game
artwork), and unless --no-git runs git init and adds this kit as the submodule kit/.

What it cannot know is marked TODO in the generated files (PORT_STATUS.md lists them): the state
field, the frame rate, the controls, the font sizes and which data files the engine really opens.
"""
from .reference import flat_names
import argparse
import datetime
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

from .config import KIT

TEMPLATES = KIT / "templates" / "game"
CANVAS_BASES = {"javax/microedition/lcdui/Canvas", "com/nokia/mid/ui/FullCanvas", "javax/microedition/lcdui/game/GameCanvas"}
TEXT_SUFFIXES = {".json", ".md", ".txt", ".py", ".ps1", ".bat", ".h", ".cpp", ".rc", ".yml", ".java", ".map", ".gradle", ".xml",
                 ".properties", ""}


def class_info(data: bytes):
    """(this, super, interfaces) of a class file, as internal names."""
    count = struct.unpack(">H", data[8:10])[0]
    pos, i, utf8, classes = 10, 1, {}, {}
    while i < count:
        tag = data[pos]
        if tag == 1:
            n = struct.unpack(">H", data[pos + 1:pos + 3])[0]
            utf8[i] = data[pos + 3:pos + 3 + n].decode("utf-8", "replace")
            pos += 3 + n
        elif tag == 7:
            classes[i] = struct.unpack(">H", data[pos + 1:pos + 3])[0]
            pos += 3
        else:
            pos += {3: 5, 4: 5, 5: 9, 6: 9, 8: 3, 9: 5, 10: 5, 11: 5, 12: 5, 15: 4, 16: 3, 17: 5, 18: 5, 19: 3, 20: 3}[tag]
            if tag in (5, 6):
                i += 1
        i += 1
    name = lambda idx: utf8[classes[idx]] if idx else None
    this, sup, n_if = struct.unpack(">HHH", data[pos + 2:pos + 8])
    ifaces = [name(struct.unpack(">H", data[pos + 8 + 2 * k:pos + 10 + 2 * k])[0]) for k in range(n_if)]
    return name(this), name(sup), ifaces


def c_string(text: str) -> str:
    """A C++ narrow string literal holding text as UTF-8."""
    out = []
    for b in text.encode("utf-8"):
        c = chr(b)
        if c in '"\\':
            out.append("\\" + c)
        elif 32 <= b < 127:
            out.append(c)
        else:
            out.append(f'\\x{b:02x}""')  # "" ends the hex escape before the next character
    return '"' + "".join(out) + '"'


# Optional APIs a JAR may use, and the kit's compile stub for each (j2pk/javatools.py KIT_STUBS).
OPTIONAL_APIS = [(b"javax/microedition/m3g/", "jsr184.jar"), (b"com/mascotcapsule/micro3d/v3/", "mascot3.jar")]


def read_jar(path: Path):
    data = path.read_bytes()
    info = {"sha256": hashlib.sha256(data).hexdigest(), "manifest": {}, "classes": {}, "resources": [], "stubs": []}
    with zipfile.ZipFile(path) as z:
        for entry in z.infolist():
            if entry.is_dir():
                continue
            if entry.filename.upper() == "META-INF/MANIFEST.MF":
                text = z.read(entry).decode("utf-8", "replace").replace("\r\n ", "").replace("\n ", "")
                for line in text.splitlines():
                    if ":" in line:
                        k, v = line.split(":", 1)
                        info["manifest"][k.strip()] = v.strip()
            elif entry.filename.endswith(".class"):
                body = z.read(entry)
                this, sup, ifaces = class_info(body)
                info["classes"][this] = (sup, ifaces)
                for package, stub in OPTIONAL_APIS:
                    if package in body and stub not in info["stubs"]:
                        info["stubs"].append(stub)
            elif not entry.filename.upper().startswith("META-INF/"):
                info["resources"].append(entry.filename)
    return info


def find_canvas(classes: dict) -> list[str]:
    out = []
    for name in classes:
        c, seen = name, set()
        while c in classes and c not in seen:
            seen.add(c)
            c = classes[c][0]
        if c in CANVAS_BASES:
            out.append(name)
    return out


def width_choices(w: int, h: int) -> list[tuple[int, str]]:
    """The original width and the common aspect ratios wider than it, at the original height."""
    out = [(w, "original")]
    for label, ratio in (("4:3", 4 / 3), ("16:10", 16 / 10), ("16:9", 16 / 9), ("21:9", 21 / 9)):
        x = int(round(h * ratio))
        x += x % 2
        if x > w + 8:
            out.append((x, label))
    return out


def camel(title: str) -> str:
    # "Assassin's Creed" -> AssassinsCreed: an apostrophe joins, it does not start a word
    title = re.sub(r"['’]", "", title)
    return "".join(w[:1].upper() + w[1:] for w in re.findall(r"[A-Za-z0-9]+", title))


def render(text: str, values: dict) -> str:
    for k, v in values.items():
        text = text.replace(f"@@{k}@@", str(v))
    left = re.findall(r"@@[A-Z0-9_]+@@", text)
    if left:
        raise SystemExit(f"template placeholder(s) without a value: {sorted(set(left))}")
    return text


def placeholder_art(root: Path, title: str, ico_name: str) -> None:
    """A neutral banner (1200x896 JPEG) and icon: the title on a gradient. Replace with real art."""
    try:
        from PIL import Image, ImageDraw, ImageFilter, ImageFont
    except ImportError:
        print("Pillow is not installed: add launcher/assets/banner.jpg and the .ico yourself (pip install pillow)")
        return
    import random
    rng = random.Random(title)
    w, h = 1200, 896
    img = Image.new("RGB", (w, h))
    px = img.load()
    a, b = (rng.randrange(20, 80), rng.randrange(20, 80), rng.randrange(40, 110)), (rng.randrange(0, 30),) * 3
    for y in range(h):
        t = y / (h - 1)
        for x in range(w):
            n = rng.randrange(-6, 7)
            px[x, y] = tuple(max(0, min(255, int(a[i] * (1 - t) + b[i] * t) + n)) for i in range(3))
    img = img.filter(ImageFilter.GaussianBlur(0.6))
    d = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype("arialbd.ttf", 64)
    except OSError:
        font = ImageFont.load_default()
    box = d.textbbox((0, 0), title, font=font)
    d.text(((w - (box[2] - box[0])) // 2, h - 220), title, font=font, fill=(235, 225, 200))
    assets = root / "launcher" / "assets"
    assets.mkdir(parents=True, exist_ok=True)
    img.save(assets / "banner.jpg", quality=92)
    icon = Image.new("RGBA", (256, 256), a + (255,))
    di = ImageDraw.Draw(icon)
    letter = (re.findall(r"[A-Za-z0-9]", title) or ["J"])[0].upper()
    try:
        big = ImageFont.truetype("arialbd.ttf", 180)
    except OSError:
        big = ImageFont.load_default()
    bb = di.textbbox((0, 0), letter, font=big)
    di.text(((256 - (bb[2] - bb[0])) // 2 - bb[0], (256 - (bb[3] - bb[1])) // 2 - bb[1]), letter, font=big, fill=(235, 225, 200, 255))
    icon.save(assets / ico_name, sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])


RECORD = ".j2pk-template.json"


def derived(values: dict) -> dict:
    """Values computed from the recorded ones, so records made before they existed still render."""
    title = values.get("TITLE", "")
    # Android string resources: XML-escaped, and ' and " need a backslash
    xml = title.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("'", "\\'").replace('"', '\\"')
    return {"TITLE_XML": xml}


def render_tree(values: dict) -> dict:
    """{relative posix path: bytes} of templates/game rendered with `values` (LF line ends;
    write_file gives .bat/.cmd CRLF)."""
    values = {**derived(values), **values}
    out = {}
    for src in sorted(TEMPLATES.rglob("*")):
        if src.is_dir():
            continue
        rel = str(src.relative_to(TEMPLATES).as_posix()).replace("__ID__", values["ID"]) \
            .replace("__SHORT_LOWER__", values["SHORT_LOWER"])
        if rel.endswith(".tmpl"):
            rel = rel[:-5]
        if src.suffix in TEXT_SUFFIXES or src.name.endswith(".tmpl"):
            out[rel] = render(src.read_text(encoding="utf-8"), values).encode("utf-8")
        else:
            out[rel] = src.read_bytes()
    return out


def write_file(dest: Path, data: bytes) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.suffix in (".bat", ".cmd"):
        data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
    dest.write_bytes(data)


def digest(data: bytes) -> str:
    """Hash ignoring line ends (git may check text files out with CRLF)."""
    return hashlib.sha256(data.replace(b"\r\n", b"\n")).hexdigest()


def write_record(root: Path, values: dict, files: dict) -> None:
    """What j2pk sync compares against: the values and each rendered file's hash at this kit commit."""
    r = subprocess.run(["git", "-C", str(KIT), "rev-parse", "--short", "HEAD"], capture_output=True, text=True)
    record = {"kit": r.stdout.strip(), "values": values, "files": {k: digest(v) for k, v in sorted(files.items())}}
    (root / RECORD).write_text(json.dumps(record, indent=1) + "\n", encoding="utf-8")


def main(_port, argv) -> int:
    ap = argparse.ArgumentParser(prog="j2pk new", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dir", type=Path)
    ap.add_argument("--jar", type=Path, required=True)
    ap.add_argument("--id", required=True, help="short lowercase id: the game folder, namespace of logs (e.g. tt)")
    ap.add_argument("--title", required=True)
    ap.add_argument("--screen", required=True, help="the handset's canvas size, WxH (e.g. 240x320)")
    ap.add_argument("--short", help="launcher name / user folder (default: the title in CamelCase)")
    ap.add_argument("--exe", help="game executable name (default: the id)")
    ap.add_argument("--owner", default="", help="GitHub owner for the launcher's update check")
    ap.add_argument("--platform", default="", help="microedition.platform the game expects (e.g. NokiaN73)")
    ap.add_argument("--kit-url", help="submodule URL (default: this kit's origin, else ../j2me-port-kit)")
    ap.add_argument("--jad", type=Path, help="the JAD shipped with the JAR: its properties join the manifest's "
                    "(getAppProperty; the JAD's win, as on a phone)")
    ap.add_argument("--prop", action="append", default=[], metavar="KEY=VALUE",
                    help="an app property the JAD would give (e.g. a vendor's Glu-Wap-Type=0); repeatable")
    ap.add_argument("--decompiler", choices=("vineflower", "sporeflower"), default="vineflower",
                    help="j2pk reference's decompiler (docs/PLAYBOOK.md section 1)")
    ap.add_argument("--no-git", action="store_true")
    a = ap.parse_args(argv)

    if not re.fullmatch(r"[a-z][a-z0-9_]*", a.id):
        sys.exit("--id: lowercase letters, digits and _ (it names the game folder and C++ files)")
    m = re.fullmatch(r"(\d+)x(\d+)", a.screen)
    if not m:
        sys.exit("--screen: WxH, e.g. 240x320")
    base_w, base_h = int(m.group(1)), int(m.group(2))
    root = a.dir.resolve()
    if root.exists() and any(root.iterdir()):
        sys.exit(f"{root} exists and is not empty")
    jar = read_jar(a.jar)
    man = dict(jar["manifest"])
    if a.jad:  # JAD lines are "Key: value"; UTF-8 per MIDP
        for line in a.jad.read_text(encoding="utf-8", errors="replace").splitlines():
            if ":" in line:
                k, v = line.split(":", 1)
                man[k.strip()] = v.strip()
    for kv in a.prop:
        k, v = kv.split("=", 1)
        man[k] = v
    midlet_entry = man.get("MIDlet-1", "")
    midlet = midlet_entry.split(",")[-1].strip().replace(".", "/") if midlet_entry else ""
    if midlet not in jar["classes"]:
        sys.exit(f"MIDlet-1 names {midlet!r}, which is not a class in the JAR")
    canvases = find_canvas(jar["classes"])
    if not canvases:
        sys.exit("no class extends Canvas/FullCanvas/GameCanvas")
    canvas = canvases[0]
    package = midlet.rsplit("/", 1)[0].replace("/", ".") if "/" in midlet else ""
    game_classes = sorted(c for c in jar["classes"] if c.rsplit("/", 1)[0].replace("/", ".") == package or ("/" not in c and not package))
    simple = lambda c: c.rsplit("/", 1)[-1]  # noqa: E731
    moves = flat_names(jar["classes"])  # several packages: j2pk reference puts every class in the default one
    if moves:
        package = ""
        game_classes = sorted(moves.get(c, c) for c in jar["classes"])
        midlet, canvas = moves.get(midlet, midlet), moves.get(canvas, canvas)
        print(f"  classes in several packages: all go to the default package ({len(moves)} moved)")
    # classes named like primitive type codes (b, c, i...) would make the renamer's codes ambiguous
    typecode = "L" if {simple(c) for c in game_classes} & set("bcdfijsz") else ""
    short = a.short or camel(a.title)
    exe = a.exe or a.id
    widths = width_choices(base_w, base_h)
    wide = next((x for x, label in widths if label == "16:9"), widths[-1][0])
    scale = max(1, min(4, 1000 // base_h))
    resources = sorted(jar["resources"])
    values = {
        "ID": a.id, "TITLE": a.title, "SHORT": short, "SHORT_LOWER": short.lower(), "EXE": exe,
        "JAR": a.jar.name, "SHA256": jar["sha256"],
        "MIDLET_NAME": man.get("MIDlet-Name", ""), "MIDLET_VERSION": man.get("MIDlet-Version", ""),
        "VENDOR": man.get("MIDlet-Vendor", ""), "PLATFORM": a.platform,
        "MIDLET": simple(midlet), "CANVAS": simple(canvas), "PACKAGE": package, "TYPECODE": typecode,
        "MANIFEST_CPP": ", ".join(f"{{{c_string(k)}, {c_string(v)}}}" for k, v in man.items()),
        "MANIFEST_PY": json.dumps(man, ensure_ascii=False),
        "BASE_W": base_w, "BASE_H": base_h, "WIDE_W": wide,
        "WIDTH_CHOICES": ", ".join(["0"] + [str(x) for x, _ in widths]),
        "WIDTH_HELP": ", ".join(f"{x} = {label}" for x, label in widths) + ".",
        "WIDTH_HELP_SHORT": ", ".join(f"{x}" for x, _ in widths) + " or auto",
        "SCALE_CHOICES": ", ".join(str(k) for k in range(1, scale + 1)),
        "EMIT_JSON": json.dumps([simple(c) for c in game_classes]),
        "CLASSES_JSON": json.dumps([simple(c) for c in game_classes]),
        "DATA_FILES": ", ".join(json.dumps(r) for r in resources[:40]),
        "OWNER": a.owner, "REPO": root.name, "YEAR": datetime.date.today().year,
        "DATE": datetime.date.today().isoformat(),
        "BUILD": f"{man.get('MIDlet-Name', a.title)} {man.get('MIDlet-Version', '')}, {base_w}x{base_h}".strip(),
    }

    files = render_tree(values)
    for rel, data in files.items():
        write_file(root / rel, data)
    write_record(root, values, files)
    if a.decompiler != "vineflower":  # the template leaves the default out (j2pk sync stays quiet for older ports)
        pj = root / "port.json"
        text = pj.read_text(encoding="utf-8")
        pj.write_text(text.replace('  "split_locals": true,\n', f'  "decompiler": "{a.decompiler}",\n  "split_locals": true,\n', 1),
                      encoding="utf-8", newline="\n")
    if jar["stubs"]:  # a 3D API: its compile stub joins the defaults (the runtime has no implementation yet)
        pj = root / "port.json"
        text = pj.read_text(encoding="utf-8")
        names = ["cldcapi11.jar", "midpapi20.jar", "nokiaui.jar", *sorted(jar["stubs"])]
        pj.write_text(text.replace('  "split_locals": true,\n', f'  "split_locals": true,\n  "stubs": {json.dumps(names)},\n', 1),
                      encoding="utf-8", newline="\n")
    (root / "roms").mkdir(exist_ok=True)
    shutil.copyfile(a.jar, root / "roms" / a.jar.name)
    placeholder_art(root / a.id / "port", a.title, f"{short.lower()}.ico")

    if not a.no_git:
        url = a.kit_url
        if not url:
            r = subprocess.run(["git", "-C", str(KIT), "remote", "get-url", "origin"], capture_output=True, text=True)
            url = r.stdout.strip() if r.returncode == 0 and r.stdout.strip() else "../j2me-port-kit"
        subprocess.run(["git", "init", "-q", "-b", "master", str(root)], check=True)
        subprocess.run(["git", "-C", str(root), "config", "core.safecrlf", "false"], check=True)
        # A relative URL resolves against the new repo's own location; a local path also needs file transport.
        source = str((root / url).resolve()) if url.startswith("..") else url
        subprocess.run(["git", "-C", str(root), "-c", "protocol.file.allow=always", "submodule", "add", "-q", source, "kit"], check=True)
        if url.startswith(".."):
            subprocess.run(["git", "-C", str(root), "config", "-f", ".gitmodules", "submodule.kit.url", url], check=True)
            subprocess.run(["git", "-C", str(root), "submodule", "sync", "-q"], check=True)

    print(f"new port {a.id} in {root}")
    print(f"  MIDlet {simple(midlet)}, canvas {simple(canvas)}"
          + (f" (other canvases: {', '.join(simple(c) for c in canvases[1:])})" if len(canvases) > 1 else "")
          + f", {len(game_classes)} classes, {len(resources)} resources")
    print("next: cd there, then  python kit/j2pk.py bootstrap; python kit/j2pk.py reference; read PORT_STATUS.md")
    return 0
