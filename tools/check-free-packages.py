#!/usr/bin/env python3
"""Is there anything of Apple's in here? For packages and sources that leave the owner's computer: there must be nothing (IDEA2.0.md 10.1).

  tools/check-free-packages.py DIR-WITH-PACKAGES     exit code 1 and a list of the files when there is something
  tools/check-free-packages.py --tree DIR            the same for a folder: exported sources, an installed prefix
  tools/check-free-packages.py --list                write tools/data/apple-files.json again (after apple-assets/ changed)

It goes by content, not by names, and looks into programs too, where Qt keeps built-in files, packed or not:
  file      a copy of one of Apple's files                                       (SHA-256)
  shape     the outline of one of Apple's symbols or logos, at any size          (the path's points, scaled to a square)
  picture   one of Apple's pictures, scaled or saved again                       (a difference hash of 256 bits)
  font      a font that says it is Apple's
  sound     a sound that isn't one of those tools/placeholders.py makes
  icons     anything in /usr/share/shelf/icons, which is made from the owner's pack only

What Apple's files are is in tools/data/apple-files.json: hashes, from which nothing can be drawn, so a checkout without the files can check
as well. Where apple-assets/ is there, near misses of the outlines are compared point by point. Not found: a picture cut or recoloured, a
symbol traced by hand.

It also looks for traces of the computer they come from: this account's folder and name, its owner's, the computer's name, and the list of
installed packages makepkg writes down (tools/dev/vm/free-packages.sh keeps all of them out)."""
import argparse
import hashlib
import io
import json
import os
import pwd
import re
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

try:
    from compression import zstd
except ImportError:              # Python before 3.14
    zstd = None

REPO = Path(__file__).resolve().parents[1]
LIST = REPO / "tools/data/apple-files.json"
SOURCES = ("apple-assets", "design/reference-pack", "design/references")
LOGO = REPO / "session/fastfetch/apple.txt"
NOTES = {".md", ".json", ".ini", ".theme", ".hotspot", ".toml", ".py"}   # written about the files, or by others
PICTURES = {".png", ".jpg", ".jpeg", ".webp", ".tif", ".tiff"}
SOUNDS = {".wav", ".oga", ".ogg", ".mp3", ".aif", ".aiff", ".caf", ".m4a", ".flac"}
NEAR = 18                        # of 256 bits: 9 of 10 of its icons at a quarter of the size; the nearest of Shelf's own is 22 away


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()[:20]


# ---------------------------------------------------------------- outlines
NUMBER = re.compile(r"[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?")
STEP = re.compile(r"([MmLlHhVvCcSsQqTtAaZz])([^MmLlHhVvCcSsQqTtAaZz]*)")
TAKES = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "A": 7, "Z": 0}


def points(d: str):
    """All points of a path, absolute; None for what isn't one"""
    out, x, y, sx, sy = [], 0.0, 0.0, 0.0, 0.0
    for letter, rest in STEP.findall(d):
        kind, rel, n = letter.upper(), letter.islower(), TAKES[letter.upper()]
        v = []
        if kind == "A":                                     # its flags may stand without spaces: "a1 1 0 01 2 2"
            s = rest
            while s.strip(" ,\n\t"):
                arc = []
                for i in range(7):
                    s = s.lstrip(" ,\n\t")
                    m = re.match(r"[01]", s) if i in (3, 4) else NUMBER.match(s)
                    if not m:
                        return None
                    arc.append(float(m[0]))
                    s = s[m.end():]
                v += arc
        else:
            v = [float(t) for t in NUMBER.findall(rest)]
        if kind == "Z":
            x, y = sx, sy
            continue
        if not v or len(v) % n:
            return None
        for i in range(0, len(v), n):
            a = v[i:i + n]
            ox, oy = (x, y) if rel else (0.0, 0.0)
            if kind == "H":
                x = a[0] + ox
            elif kind == "V":
                y = a[0] + oy
            else:
                pairs = [(a[5] + ox, a[6] + oy)] if kind == "A" else [(a[j] + ox, a[j + 1] + oy) for j in range(0, n, 2)]
                out += pairs[:-1]
                x, y = pairs[-1]
            out.append((x, y))
            if kind == "M" and i == 0:
                sx, sy = x, y
    return out


def outline(d: str):
    """The points in a square from 0 to 1, whatever size and place it was drawn at; None when it is too simple to say whose it is"""
    p = points(d)
    if not p or len(p) < 14:
        return None
    x0, y0 = min(q[0] for q in p), min(q[1] for q in p)
    size = max(max(q[0] for q in p) - x0, max(q[1] for q in p) - y0)
    return [((x - x0) / size, (y - y0) / size) for x, y in p] if size > 0 else None


def outline_hash(o) -> str:
    return sha(" ".join(f"{round(x * 100)},{round(y * 100)}" for x, y in o).encode())


PATH_BYTES = re.compile(rb"[Mm][ ]?[-.\d][MmLlHhVvCcSsQqTtAaZz\d .,+\-eE\n]{38,}")
PATH_WIDE = re.compile(rb"[Mm]\x00(?:[MmLlHhVvCcSsQqTtAaZz\d .,+\-eE\n]\x00){38,}")


def paths(data: bytes):
    for m in PATH_BYTES.finditer(data):
        yield m[0].decode("ascii")
    for m in PATH_WIDE.finditer(data):                      # strings of compiled QML
        yield m[0].decode("utf-16-le")


# ---------------------------------------------------------------- pictures
def picture_hash(data: bytes):
    """256 bits: where it gets lighter from left to right, after cutting it to what is drawn. None when there is too little in it"""
    from PIL import Image
    try:
        im = Image.open(io.BytesIO(data))
        im.load()
    except Exception:            # noqa: BLE001 - whatever Pillow thinks of something that only looks like a picture
        return None
    if im.width < 14 or im.height < 14:
        return None
    im = im.convert("RGBA")
    if box := im.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox():
        im = im.crop(box)
    back = Image.new("RGBA", im.size, (128, 128, 128, 255))
    back.alpha_composite(im)
    small = back.convert("L").resize((17, 16), Image.Resampling.BOX).tobytes()
    bits = [small[r * 17 + c + 1] - small[r * 17 + c] > 3 for r in range(16) for c in range(16)]
    n = sum(bits)
    return None if n < 40 or n > 216 else sum(1 << i for i, b in enumerate(bits) if b)


# ---------------------------------------------------------------- what is inside a file
def packed(data: bytes):
    """Files that Qt's rcc packed into a program: Zstandard frames and zlib streams"""
    if zstd:
        at = data.find(b"\x28\xb5\x2f\xfd")
        while at >= 0:
            try:
                yield zstd.ZstdDecompressor().decompress(data[at:at + (1 << 24)])
            except (zstd.ZstdError, EOFError):
                pass
            at = data.find(b"\x28\xb5\x2f\xfd", at + 4)
    for m in re.finditer(rb"\x00[\x00-\x0f]..\x78[\x01\x5e\x9c\xda]", data, re.S):     # qCompress: the length, then zlib
        try:
            got = zlib.decompressobj().decompress(data[m.start() + 4:m.start() + 4 + (1 << 24)])
        except zlib.error:
            continue
        if len(got) == int.from_bytes(m[0][:4], "big"):
            yield got


def inner_files(data: bytes):
    """Pictures and SVGs that lie in there as they are"""
    at = data.find(b"\x89PNG\r\n\x1a\n")
    while at >= 0:
        end = data.find(b"IEND", at)
        if end < 0:
            break
        yield data[at:end + 8]
        at = data.find(b"\x89PNG\r\n\x1a\n", end)
    for m in re.finditer(rb"<svg[ >].*?</svg>\n?", data, re.S):
        yield m[0]


def xcursor(data: bytes):
    """The pictures of an X11 pointer, the biggest only"""
    from PIL import Image
    u = lambda p: int.from_bytes(data[p:p + 4], "little")
    best = None
    for i in range(min(u(12), 400)):
        at = u(16 + 12 * i + 8)
        if u(at + 4) == 0xFFFD0002 and (best is None or u(at + 16) > best[0]):
            best = (u(at + 16), u(at + 20), at + u(at))
    if best:
        w, h, at = best
        b, g, r, a = Image.frombytes("RGBA", (w, h), data[at:at + w * h * 4]).split()
        out = io.BytesIO()
        Image.merge("RGBa", (r, g, b, a)).convert("RGBA").save(out, "PNG")
        yield out.getvalue()


# ---------------------------------------------------------------- Apple's side
def make_list() -> dict:
    files, shapes, pictures = {sha(LOGO.read_bytes())}, set(), set()   # needs the files
    for top in SOURCES:
        for p in sorted((REPO / top).rglob("*")):
            if not p.is_file() or p.is_symlink() or p.suffix.lower() in NOTES or p.stat().st_size <= 64 or p.name.startswith(("LICENSE", "SOURCE", "LEGAL")):
                continue
            data = p.read_bytes()
            files.add(sha(data))
            if p.suffix == ".svg":
                shapes |= {outline_hash(o) for d in paths(data) if (o := outline(d))}
            if top != "apple-assets":
                continue                                    # stills of whole screens: the files are enough
            for pic in xcursor(data) if data[:4] == b"Xcur" else [data] if p.suffix.lower() in PICTURES else []:
                if (h := picture_hash(pic)) is not None:
                    pictures.add(f"{h:064x}")
    return {"$comment": "Written by tools/check-free-packages.py --list. Hashes only: nothing of Apple's can be made from them.",
            "files": sorted(files), "shapes": sorted(shapes), "pictures": sorted(pictures)}


class Apple:
    def __init__(self):
        known = json.loads(LIST.read_text(encoding="utf-8"))
        self.files, self.shapes = set(known["files"]), set(known["shapes"])
        self.pictures = [int(p, 16) for p in known["pictures"]]
        self.outlines = {}                                  # number of points -> outlines, to compare near misses
        for p in (REPO / "apple-assets/symbols").glob("*.svg"):
            for o in filter(None, map(outline, paths(p.read_bytes()))):
                self.outlines.setdefault(len(o), []).append(o)

    def has_shape(self, d: str) -> bool:
        o = outline(d)
        if not o:
            return False
        if outline_hash(o) in self.shapes:
            return True
        return any(all(abs(a[0] - b[0]) < 0.02 and abs(a[1] - b[1]) < 0.02 for a, b in zip(o, other)) for other in self.outlines.get(len(o), []))

    def has_picture(self, data: bytes) -> bool:
        h = picture_hash(data)
        return h is not None and any((h ^ p).bit_count() <= NEAR for p in self.pictures)

    def kinds(self, name: str, data: bytes, own_sounds: set, depth=0) -> set:
        """What of Apple's is in this file"""
        out = set()
        if len(data) > 64 and sha(data) in self.files:
            out.add("file")
        if name.startswith("/usr/share/shelf/icons/"):
            out.add("icons")
        if Path(name).suffix.lower() in SOUNDS and sha(data) not in own_sounds:
            out.add("sound")
        if data[:4] in (b"OTTO", b"ttcf", b"true", b"\x00\x01\x00\x00") and any(w.encode(c) in data for w in ("Apple Inc", "SF Pro", "SF Mono", "SF Compact") for c in ("ascii", "utf-16-be")):
            out.add("font")
        if data[:4] == b"Xcur":
            pics = list(xcursor(data))
        elif Path(name).suffix.lower() in PICTURES or data[:4] in (b"\x89PNG", b"\xff\xd8\xff\xe0", b"\xff\xd8\xff\xe1"):
            pics = [data]
        else:
            pics = []
        if any(map(self.has_picture, pics)):
            out.add("picture")
        if any(map(self.has_shape, paths(data))) if not pics else False:
            out.add("shape")
        if depth == 0 and data[:4] == b"\x7fELF":
            for inner in (*packed(data), *inner_files(data)):
                out |= {k + " inside" for k in self.kinds("", inner, own_sounds, 1)}
        return out


# ---------------------------------------------------------------- this computer's side
def own_words() -> set:
    me, host = pwd.getpwuid(os.getuid()), os.uname().nodename
    people = " ".join(re.findall(r"^# Maintainer: ([^<\n]+?)\s*(?:<|$)", (REPO / "packaging/arch/shelf/PKGBUILD").read_text(), re.M)).split()
    # the bare names only where they can't be ordinary words
    ordinary = ("archlinux", "localhost", "cachyos", "tester", "builder", "developers")
    return {me.pw_dir, f"/home/{me.pw_name}", *(w for w in (me.pw_name, host, *people) if len(w) > 5 and w.lower() not in ordinary)}


def about_this_computer(data: bytes, words: set) -> set:
    out = set()
    # as it stands, and as Qt keeps its texts
    if any(re.search(rb"(?<!\w)(?:" + b"|".join(re.escape(w.encode()) for w in sorted(words)) + rb")(?!\w)", d, re.I) for d in (data, data[::2], data[1::2])):
        out.add("name of this account or computer")
    if data.startswith(b"format = 2") and data.count(b"\ninstalled = ") > 20:
        out.add("list of what is installed on this computer")
    return out


# ---------------------------------------------------------------- the run
def own_sounds() -> set:
    """What tools/placeholders.py makes, made again"""
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, REPO / "tools/placeholders.py", "--own", tmp, "--only", "sounds"], check=True, stdout=subprocess.DEVNULL)
        return {sha(p.read_bytes()) for p in Path(tmp).rglob("*.wav")}


def check_tree(root: Path, apple: Apple, sounds: set, words: set = frozenset()) -> tuple[list[tuple[str, set]], int]:
    found, seen = [], 0
    for f in sorted(root.rglob("*")):
        rel = f.relative_to(root)
        if f.is_symlink() or not f.is_file() or rel.parts[0] == ".git":
            continue
        seen += 1
        data = f.read_bytes()
        # in a dictionary such a name is a word
        if kinds := apple.kinds(f"/{rel}", data, sounds) | (about_this_computer(data, words) if words and "dictionary" not in rel.parts else set()):
            found.append((f"/{rel}", kinds))
    return found, seen


def report(what: str, found, seen: int) -> int:
    print(f"{what}: {seen} files, {len(found)} that must not leave this computer")
    for name, kinds in found:
        print(f"  {name}: {', '.join(sorted(kinds))}")
    return len(found)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder", nargs="?", type=Path)
    ap.add_argument("--tree", type=Path)
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    if a.list:
        LIST.parent.mkdir(exist_ok=True)
        known = make_list()
        LIST.write_text("{\n" + ",\n".join(f" {json.dumps(k)}: {json.dumps(v, indent=0) if isinstance(v, list) else json.dumps(v)}" for k, v in known.items()) + "\n}\n")
        print({k: len(v) for k, v in known.items() if k[0] != "$"})
        return 0
    if not (a.tree or a.folder):
        ap.error("a folder with packages, or --tree DIR")
    apple, sounds, words, total = Apple(), own_sounds(), own_words(), 0
    if a.tree:
        total += report(str(a.tree), *check_tree(a.tree, apple, sounds, words))
        where = "the folder"
    else:
        packages = [p for p in sorted(a.folder.glob("shelf*.pkg.tar.zst")) if "-debug-" not in p.name]
        if not packages:
            sys.exit(f"no packages in {a.folder}")
        for package in packages:
            with tempfile.TemporaryDirectory() as tmp:
                subprocess.run(["bsdtar", "-xf", package, "-C", tmp], check=True)
                total += report(package.name.rsplit("-", 3)[0], *check_tree(Path(tmp), apple, sounds, words))
        where = f"{len(packages)} packages"
    print(f"RESULT {'ok, nothing of Apple or of this computer' if not total else f'{total} files that must not leave this computer'} in {where}")
    return bool(total)


if __name__ == "__main__":
    sys.exit(main())
