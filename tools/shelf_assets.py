#!/usr/bin/env python3
"""shelf-assets — import, convert and check the owner's local Apple asset pack (IDEA.md 4.1).

    shelf-assets import <dir> [--replace]   copy raw files in, convert, record SHA-256 in manifest.toml
    shelf-assets check                      list missing / altered / unconverted items (exit 1 if any required missing)
    shelf-assets symbols                    list SF Symbol names referenced by the code (what to export)
    shelf-assets fetch-fonts [dir]          download Apple's font .dmgs from developer.apple.com and import
    shelf-assets status --json              machine-readable state (used by shelf-firstrun)

Pack root: $SHELF_ASSETS or ~/.local/share/shelf/apple-assets/
Nothing here is ever committed; missing items fall back to FOSS placeholders so builds never break.
Stdlib only. External converters (7z, xcursorgen, icns2png|Pillow, heif-convert, ffmpeg, fc-cache) are
used when present; missing converters leave the item 'raw' and `check` says what to install.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
HOME = Path.home()
PACK = Path(os.environ.get("SHELF_ASSETS", HOME / ".local/share/shelf/apple-assets"))
FONT_DIR = Path(os.environ.get("SHELF_FONT_DIR", HOME / ".local/share/fonts/shelf"))
ICON_DIR = Path(os.environ.get("SHELF_ICON_DIR", HOME / ".local/share/icons"))
SOUND_DIR = Path(os.environ.get("SHELF_SOUND_DIR", HOME / ".local/share/sounds/shelf"))
FONTCONF = Path(os.environ.get("SHELF_FONTCONF", HOME / ".config/fontconfig/conf.d/60-shelf.conf"))

# ------------------------------------------------------------------ what the pack should contain
# required=True items block `check`; the rest only warn.
FONT_FAMILIES = {  # family -> (required, filename regex)
    "SF Pro": (True, r"^SF-Pro(-|\.)"),
    "SF Pro Rounded": (False, r"^SF-Pro-Rounded"),
    "SF Compact": (False, r"^SF-Compact"),
    "SF Mono": (True, r"^SF-?Mono"),
    "New York": (False, r"^NewYork"),
}

# Xcursor name -> legacy aliases. Owner supplies <name>.png (+ optional <name>.hotspot "x y" at 64px,
# or [cursors.hotspots] in manifest). Animated cursors: wait-01.png, wait-02.png ...
CURSORS = {
    "default": ["left_ptr", "arrow", "top_left_arrow"],
    "text": ["xterm", "ibeam"],
    "pointer": ["hand2", "hand1", "pointing_hand"],
    "grab": ["openhand"], "grabbing": ["closedhand", "dnd-none"],
    "not-allowed": ["crossed_circle", "forbidden"],
    "crosshair": ["cross", "tcross"],
    "ew-resize": ["sb_h_double_arrow", "col-resize", "e-resize", "w-resize", "size_hor"],
    "ns-resize": ["sb_v_double_arrow", "row-resize", "n-resize", "s-resize", "size_ver"],
    "nwse-resize": ["bd_double_arrow", "nw-resize", "se-resize", "size_fdiag"],
    "nesw-resize": ["fd_double_arrow", "ne-resize", "sw-resize", "size_bdiag"],
    "copy": ["dnd-copy"], "alias": ["dnd-link", "link"], "context-menu": [],
    "help": ["question_arrow", "whats_this"], "zoom-in": [], "zoom-out": [],
    "wait": ["watch"], "progress": ["left_ptr_watch", "half-busy"],
}
CURSOR_REQUIRED = {"default", "text", "pointer", "wait"}
CURSOR_SIZES = (24, 32, 48, 64)

APP_ICONS = {  # Shelf icon name -> required
    "finder": True, "system-settings": True, "calculator": False, "textedit": False, "preview": True,
    "terminal": True, "activity-monitor": True, "app-store": True, "screenshot": False,
    "archive-utility": False, "disk-utility": False, "font-book": False, "console": False,
    "system-information": False, "quicklook": False, "jarvis": False, "trash-empty": True,
    "trash-full": True, "folder": True, "downloads-stack": False, "apps": True,
}
# MyDockFinder theme packs (Steam Workshop app 1787090) name icons after the Windows exe they replace.
# Only these are taken from a pack's icons/ folder; the rest (third-party Windows apps) are skipped.
MYDOCKFINDER_ICONS = {
    "explorer": "finder", "systemsettings": "system-settings", "calculatorapp": "calculator",
    "calculator": "calculator", "notepad": "textedit", "textedit": "textedit", "preview": "preview",
    "quicklook": "quicklook", "windowsterminal": "terminal", "terminal": "terminal",
    "taskmgr": "activity-monitor", "winstore-app": "app-store", "app-store": "app-store",
    "snippingtool": "screenshot", "winrar": "archive-utility", "partitionwizard": "disk-utility",
    "fontbase": "font-book", "trash-empty": "trash-empty", "trash-full": "trash-full",
    "folder": "folder", "pad": "apps", "siri": "jarvis",   # Jarvis sits where Siri does
}
# Shelf wallpaper id -> required. "golden-gate" is macOS 27's default (dynamic Light/Dark HEIC: frame 1 light,
# frame 2 dark); the bridge photos are its alternates. Specific ids first: _alias matches by substring.
WALLPAPERS = {"golden-gate-bridge-sunset": False, "golden-gate-bridge-night": False, "golden-gate": True}
# Frames are stored at most this wide: the desktop decodes the PNG at every start and 6K costs ~0.5 s.
WALLPAPER_MAX_W = int(os.environ.get("SHELF_WALLPAPER_MAX", "3840"))
# Account pictures (any folder named user-pictures): squared to PNG for the Setup Assistant and the login screen
USER_PICTURE_EXTS = (".png", ".jpg", ".jpeg", ".tif", ".tiff")
USER_PICTURE_SIZE = 512
SOUNDS = {  # Shelf sound id -> (required, freedesktop sound-theme names)
    "alert": (True, ["dialog-warning", "bell"]),
    "screenshot": (True, ["screen-capture", "camera-shutter"]),
    "trash": (False, ["trash-empty"]),
    "volume-tick": (True, ["audio-volume-change"]),
    "notification": (True, ["message-new-instant", "message"]),
    "login": (False, ["desktop-login"]),
}


@dataclass
class Entry:
    category: str
    name: str
    raw: str            # path relative to PACK
    sha256: str
    status: str = "raw"  # raw | converted | failed
    outputs: list[str] = field(default_factory=list)
    note: str = ""


# ------------------------------------------------------------------ manifest (tiny TOML writer)
def _q(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def load_manifest() -> dict[str, Entry]:
    p = PACK / "manifest.toml"
    if not p.exists():
        return {}
    data = tomllib.loads(p.read_text(encoding="utf-8"))
    return {f"{e['category']}/{e['name']}": Entry(**e) for e in data.get("asset", [])}


def save_manifest(entries: dict[str, Entry]) -> None:
    PACK.mkdir(parents=True, exist_ok=True)
    lines = ["# Shelf Apple asset pack manifest. Written by shelf-assets; private, never commit.",
             f"updated = {_q(datetime.now(timezone.utc).isoformat(timespec='seconds'))}", ""]
    for key in sorted(entries):
        e = entries[key]
        lines += ["[[asset]]", f"category = {_q(e.category)}", f"name = {_q(e.name)}", f"raw = {_q(e.raw)}",
                  f"sha256 = {_q(e.sha256)}", f"status = {_q(e.status)}",
                  "outputs = [" + ", ".join(_q(o) for o in e.outputs) + "]", f"note = {_q(e.note)}", ""]
    tmp = PACK / "manifest.toml.tmp"
    tmp.write_text("\n".join(lines), encoding="utf-8")
    tmp.replace(PACK / "manifest.toml")


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def have(tool: str) -> bool:
    return shutil.which(tool) is not None


def run(cmd: list[str], **kw) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, check=True, capture_output=True, text=True, **kw)


# ------------------------------------------------------------------ classification
def slug(s: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-")


def classify(p: Path) -> tuple[str, str] | None:
    """Return (category, logical name) for a source file, or None to skip."""
    ext = p.suffix.lower()
    parts = {x.lower() for x in p.parts}
    stem = slug(p.stem)
    if ext == ".dmg":
        return "fonts-dmg", p.stem
    if ext in (".otf", ".ttf"):
        return "fonts", p.name
    if ext in USER_PICTURE_EXTS and "user-pictures" in parts:
        # account pictures for the Setup Assistant (saved to ~/.face.icon for the login screen)
        return "user-pictures", stem
    if ext == ".icns":
        return "icons", _alias(stem, APP_ICONS)
    if ext in (".heic", ".heif"):
        return "wallpapers", _alias(stem, WALLPAPERS)
    if ext in (".jpg", ".jpeg", ".png") and p.parent.name.lower() in ("wallpapers", "golden-gate") \
            and _alias(stem, WALLPAPERS) in WALLPAPERS and not stem.endswith(("-light", "-dark", "-6k")):
        # still photos (the bridge alternates); light/dark PNG renders of the dynamic HEIC are skipped
        return "wallpapers", _alias(stem, WALLPAPERS)
    if ext in (".aiff", ".aif", ".caf", ".wav", ".m4a", ".mp3", ".oga", ".ogg"):
        return "sounds", _alias(stem, SOUNDS)
    if ext == ".svg" and ("symbols" in parts or "sf-symbols" in parts):
        return "symbols", p.stem  # keep dotted SF names, e.g. gearshape.fill
    if ext == ".png" and "cursors" in parts:
        return "cursors", p.stem
    if ext == "" and "cursors" in parts and _is_xcursor(p):
        # a ready-made Xcursor theme (e.g. macOS 27 Golden Gate cursors extracted from Apple's restore image): used
        # as is, over the cursors built from PNGs
        return "xcursors", p.name
    if ext == ".png" and p.parent.name.lower() == "icons" and (p.parent / "config.ini").exists():
        # a MyDockFinder theme pack (icons/config.ini). `<exe>_dark.png` files, and every icon of a pack whose
        # folder is named *dark*, become the Dark Mode variant `<id>-dark` (AppIcon asks for it first in Dark Mode).
        dark = stem.endswith("-dark") or "dark" in p.parent.parent.name.lower()
        base = stem[:-5] if stem.endswith("-dark") else stem
        if base not in MYDOCKFINDER_ICONS:
            return None
        return "icons", MYDOCKFINDER_ICONS[base] + ("-dark" if dark else "")
    if ext == ".png" and (p.parent / "SOURCES.md").exists() and "icons" in parts:
        # a collected set: <shelf-id>.png and <shelf-id>-dark.png
        return "icons", stem
    if ext in (".png", ".svg", ".pdf") and ("logo" in stem or "apple" in stem) and "symbols" not in parts:
        return "branding", stem
    if ext == ".hotspot" and "cursors" in parts:
        return "cursors", p.name
    return None


def _is_xcursor(p: Path) -> bool:
    try:
        with open(p, "rb") as f:
            return f.read(4) == b"Xcur"
    except OSError:
        return False


def _alias(stem: str, known: dict) -> str:
    """Map Apple file names to Shelf ids: 'System Settings' -> system-settings, 'AppStore' -> app-store."""
    squash = stem.replace("-", "")
    for k in known:
        if k.replace("-", "") == squash or k.replace("-", "") in squash:
            return k
    return stem


# ------------------------------------------------------------------ converters
def convert_font_dmg(src: Path) -> tuple[str, list[str], str]:
    """Apple font .dmg -> .pkg (xar) -> Payload (cpio) -> *.otf/ttf. 7z unpacks every layer."""
    if not have("7z"):
        return "raw", [], "install 7zip to extract fonts from .dmg"
    out: list[str] = []
    with tempfile.TemporaryDirectory() as td:
        t = Path(td)
        layer = [src]
        for depth in range(6):  # dmg -> hfs -> pkg -> Payload~ -> Payload -> fonts
            nxt = []
            for f in layer:
                d = t / f"l{depth}_{len(nxt)}"
                r = subprocess.run(["7z", "x", "-y", f"-o{d}", str(f)], capture_output=True)
                if r.returncode != 0:
                    continue
                for g in d.rglob("*"):
                    if g.is_file():
                        if g.suffix.lower() in (".otf", ".ttf"):
                            FONT_DIR.mkdir(parents=True, exist_ok=True)
                            dest = FONT_DIR / g.name
                            shutil.copy2(g, dest)
                            out.append(str(dest))
                        elif g.suffix.lower() in (".pkg", ".hfs", "") or g.name.startswith("Payload"):
                            nxt.append(g)
            if out or not nxt:
                break
            layer = nxt
    if not out:
        return "failed", [], "no fonts found inside dmg"
    return "converted", sorted(set(out)), ""


def convert_font(src: Path) -> tuple[str, list[str], str]:
    FONT_DIR.mkdir(parents=True, exist_ok=True)
    dest = FONT_DIR / src.name
    shutil.copy2(src, dest)
    return "converted", [str(dest)], ""


def convert_icon(src: Path, name: str) -> tuple[str, list[str], str]:
    sizes = (16, 22, 24, 32, 48, 64, 128, 256, 512, 1024)
    theme = ICON_DIR / "Shelf"
    outs = []
    try:
        from PIL import Image  # type: ignore
        im = Image.open(src)
        im.load()
        avail = im.info.get("sizes") or []  # icns: [(w, h, scale), ...]
        if avail:
            w, h, sc = max(avail, key=lambda s: s[0] * s[2])
            try:
                im.load(scale=sc)  # type: ignore[call-arg]  # IcnsImageFile picks the largest rep
            except TypeError:
                pass
        base = im.convert("RGBA")
        for s in sizes:
            d = theme / f"{s}x{s}" / "apps" / f"shelf-{name}.png"
            d.parent.mkdir(parents=True, exist_ok=True)
            base.resize((s, s), Image.Resampling.LANCZOS).save(d)
            outs.append(str(d))
        return "converted", outs, ""
    except ImportError:
        pass
    if have("icns2png") and have("magick"):
        with tempfile.TemporaryDirectory() as td:
            run(["icns2png", "-x", "-o", td, str(src)])
            pngs = sorted(Path(td).glob("*.png"), key=lambda p: p.stat().st_size)
            if not pngs:
                return "failed", [], "icns2png produced nothing"
            for s in sizes:
                d = theme / f"{s}x{s}" / "apps" / f"shelf-{name}.png"
                d.parent.mkdir(parents=True, exist_ok=True)
                run(["magick", str(pngs[-1]), "-resize", f"{s}x{s}", str(d)])
                outs.append(str(d))
        return "converted", outs, ""
    return "raw", [], "install python-pillow (or libicns + imagemagick) to convert .icns"


def _fit_frames(frames: list[str]) -> None:
    try:
        from PIL import Image  # type: ignore
    except ImportError:
        return
    for f in frames:
        with Image.open(f) as im:
            if im.width <= WALLPAPER_MAX_W:
                continue
            small = im.convert("RGB").resize((WALLPAPER_MAX_W, round(im.height * WALLPAPER_MAX_W / im.width)),
                                             Image.Resampling.LANCZOS)
        small.save(f, optimize=False, compress_level=3)


def convert_wallpaper(src: Path, name: str) -> tuple[str, list[str], str]:
    """HEIC (incl. dynamic multi-image) -> PNG frames; JPG/PNG photos -> one PNG. Frames are capped at
    WALLPAPER_MAX_W. Time-of-day metadata (apple_desktop:h24/solar XMP) is kept raw for shelf-shell."""
    out_dir = PACK / "wallpapers" / name
    out_dir.mkdir(parents=True, exist_ok=True)
    if src.suffix.lower() in (".jpg", ".jpeg", ".png"):
        try:
            from PIL import Image  # type: ignore
        except ImportError:
            return "raw", [], "install python-pillow to convert photo wallpapers"
        dest = out_dir / f"{name}.png"
        with Image.open(src) as im:
            im.convert("RGB").save(dest, compress_level=3)
        _fit_frames([str(dest)])
        return "converted", [str(dest)], ""
    if have("heif-convert"):
        r = subprocess.run(["heif-convert", "--with-aux", str(src), str(out_dir / f"{name}.png")],
                           capture_output=True, text=True)
        if r.returncode != 0:
            r = subprocess.run(["heif-convert", str(src), str(out_dir / f"{name}.png")], capture_output=True, text=True)
        frames = sorted(str(p) for p in out_dir.glob("*.png"))
        if frames:
            _fit_frames(frames)
            return "converted", frames, f"{len(frames)} frame(s)"
        return "failed", [], r.stderr.strip()[:200]
    return "raw", [], "install libheif (heif-convert) to convert HEIC wallpapers"


def convert_user_picture(src: Path, name: str) -> tuple[str, list[str], str]:
    """Any still image (TIFF too: Qt reads TIFF only with qt6-imageformats) -> square USER_PICTURE_SIZE PNG."""
    try:
        from PIL import Image  # type: ignore
    except ImportError:
        return "raw", [], "install python-pillow to convert user pictures"
    out = PACK / "user-pictures" / f"{name}.png"
    out.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(src) as im:
        im = im.convert("RGBA")
        side = min(im.size)
        left, top = (im.width - side) // 2, (im.height - side) // 2
        im.crop((left, top, left + side, top + side)) \
          .resize((USER_PICTURE_SIZE, USER_PICTURE_SIZE), Image.Resampling.LANCZOS).save(out, compress_level=6)
    return "converted", [str(out)], ""


def convert_sound(src: Path, name: str) -> tuple[str, list[str], str]:
    SOUND_DIR.mkdir(parents=True, exist_ok=True)
    (SOUND_DIR.parent / "shelf" / "index.theme").write_text(
        "[Sound Theme]\nName=Shelf\nInherits=freedesktop\nDirectories=stereo\n\n[stereo]\nOutputProfile=stereo\n")
    dest_dir = SOUND_DIR / "stereo"
    dest_dir.mkdir(parents=True, exist_ok=True)
    dest = dest_dir / f"shelf-{name}.oga"
    if src.suffix.lower() == ".oga":
        shutil.copy2(src, dest)
    elif have("ffmpeg"):
        run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(src), "-c:a", "libvorbis", "-q:a", "6", str(dest)])
    else:
        return "raw", [], "install ffmpeg to convert sounds"
    outs = [str(dest)]
    for alias in SOUNDS.get(name, (False, []))[1]:
        link = dest_dir / f"{alias}.oga"
        if link.exists() or link.is_symlink():
            link.unlink()
        try:
            link.symlink_to(dest.name)
        except OSError:
            shutil.copy2(dest, link)
        outs.append(str(link))
    return "converted", outs, ""


def build_cursor_theme(entries: dict[str, Entry]) -> list[str]:
    """Build Xcursor theme 'Shelf' from all imported cursor PNGs. Called after every import."""
    if not have("xcursorgen") and not any(e.category == "xcursors" for e in entries.values()):
        if any(e.category == "cursors" for e in entries.values()):
            print("cursors imported but NOT built: install xorg-xcursorgen, then run `shelf-assets import` again")
        return []
    try:
        from PIL import Image  # type: ignore
    except ImportError:
        Image = None
    hotspots = {}
    for e in entries.values():
        if e.category == "cursors" and e.name.endswith(".hotspot"):
            x, y = (PACK / e.raw).read_text().split()[:2]
            hotspots[e.name[:-8]] = (int(x), int(y))
    pngs: dict[str, list[Path]] = {}
    for e in entries.values():
        if e.category == "cursors" and not e.name.endswith(".hotspot"):
            base = re.sub(r"-\d+$", "", e.name)  # wait-01, wait-02 -> animated 'wait'
            pngs.setdefault(base, []).append(PACK / e.raw)
    xcursors = {e.name: PACK / e.raw for e in entries.values() if e.category == "xcursors"}
    if not have("xcursorgen"):
        pngs = {}
    theme = ICON_DIR / "Shelf" / "cursors"
    theme.mkdir(parents=True, exist_ok=True)
    meta = "[Icon Theme]\nName=Shelf\nInherits=breeze_cursors\n"
    (ICON_DIR / "Shelf" / "cursor.theme").write_text(meta)
    # KDE's cursor tools (plasma-apply-cursortheme, Settings) only list themes that have an index.theme. The Shelf
    # dir also holds app icons, so never overwrite an index.theme that describes icon directories.
    index = ICON_DIR / "Shelf" / "index.theme"
    if not index.exists() or "Directories=" not in index.read_text(errors="ignore"):
        index.write_text(meta)
    outs = []
    with tempfile.TemporaryDirectory() as td:
        for cname, files in pngs.items():
            if cname in xcursors:
                continue
            files.sort()
            hx, hy = hotspots.get(cname, (0, 0))  # in 64px space
            cfg = []
            for i, f in enumerate(files):
                for s in CURSOR_SIZES:
                    scaled = Path(td) / f"{cname}-{i}-{s}.png"
                    if Image:
                        Image.open(f).convert("RGBA").resize((s, s), Image.Resampling.LANCZOS).save(scaled)
                    else:
                        shutil.copy2(f, scaled)
                    delay = " 40" if len(files) > 1 else ""  # beach ball: 25 fps
                    cfg.append(f"{s} {round(hx * s / 64)} {round(hy * s / 64)} {scaled}{delay}")
            cfgp = Path(td) / f"{cname}.cfg"
            cfgp.write_text("\n".join(cfg) + "\n")
            out = theme / cname
            run(["xcursorgen", str(cfgp), str(out)])
            outs.append(str(out))
            for alias in CURSORS.get(cname, []):
                link = theme / alias
                if link.exists() or link.is_symlink():
                    link.unlink()
                if alias in xcursors:
                    continue
                link.symlink_to(cname)
    for name, src in sorted(xcursors.items()):
        dest = theme / name
        if dest.exists() or dest.is_symlink():
            dest.unlink()
        shutil.copy2(src, dest)
        outs.append(str(dest))
    return outs


def write_fontconfig() -> str:
    """Aliases from IDEA.md 4.2 plus Mac-like rendering. Only touches a Shelf-owned file."""
    FONTCONF.parent.mkdir(parents=True, exist_ok=True)
    aliases = ["-apple-system", "system-ui", "BlinkMacSystemFont", "sans-serif", "Helvetica Neue", "Helvetica"]
    mono = ["monospace", "ui-monospace", "Menlo", "Monaco", "SFMono-Regular"]
    def alias(fam, target, fallback):
        return (f'  <alias binding="strong"><family>{fam}</family>'
                f"<prefer><family>{target}</family><family>{fallback}</family></prefer></alias>")
    xml = ['<?xml version="1.0"?>', '<!DOCTYPE fontconfig SYSTEM "fonts.dtd">',
           "<!-- Written by shelf-assets. Shelf-owned; safe to delete. -->", "<fontconfig>",
           f"  <dir>{FONT_DIR}</dir>"]
    xml += [alias(a, "SF Pro", "Inter") for a in aliases]
    xml += [alias(a, "SF Mono", "JetBrains Mono") for a in mono]
    xml += [alias("ui-rounded", "SF Pro Rounded", "SF Pro"), alias("ui-serif", "New York", "serif"),
            '  <match target="font">',
            '    <edit name="antialias" mode="assign"><bool>true</bool></edit>',
            '    <edit name="rgba" mode="assign"><const>none</const></edit>',
            '    <edit name="hinting" mode="assign"><bool>true</bool></edit>',
            '    <edit name="hintstyle" mode="assign"><const>hintslight</const></edit>',
            '    <edit name="lcdfilter" mode="assign"><const>lcdnone</const></edit>',
            "  </match>", "</fontconfig>"]
    FONTCONF.write_text("\n".join(xml) + "\n", encoding="utf-8")
    if have("fc-cache"):
        subprocess.run(["fc-cache", "-f", str(FONT_DIR)], capture_output=True)
    return str(FONTCONF)


# ------------------------------------------------------------------ commands
APPLE_FONT_DMGS = ("SF-Pro", "SF-Compact", "SF-Mono", "NY")
APPLE_FONT_URL = "https://devimages-cdn.apple.com/design/resources/download/{}.dmg"  # developer.apple.com/fonts


def cmd_fetch_fonts(dest: Path) -> int:
    """Download Apple's font packages from Apple's own CDN (not third-party mirrors), then import them."""
    import urllib.request
    dest.mkdir(parents=True, exist_ok=True)
    for name in APPLE_FONT_DMGS:
        out = dest / f"{name}.dmg"
        if out.exists() and out.stat().st_size > 0:
            print(f"have      {out}")
            continue
        print(f"download  {APPLE_FONT_URL.format(name)}")
        tmp = out.with_suffix(".part")
        urllib.request.urlretrieve(APPLE_FONT_URL.format(name), tmp)
        tmp.replace(out)
    return cmd_import(dest, replace=False)


def cmd_import(src_root: Path, replace: bool) -> int:
    if not src_root.is_dir():
        print(f"error: {src_root} is not a directory", file=sys.stderr)
        return 2
    entries = load_manifest()
    imported = skipped = refused = duplicates = 0
    first_source: dict[str, Path] = {}   # key -> the file that supplied it in this run (first in sorted path order)
    for p in sorted(src_root.rglob("*")):
        if not p.is_file():
            continue
        c = classify(p)
        if not c:
            skipped += 1
            continue
        cat, name = c
        key = f"{cat}/{name}"
        if key in first_source:   # the same asset again elsewhere in the pack: not a conflict with the manifest
            duplicates += 1
            continue
        first_source[key] = p
        digest = sha256(p)
        old = entries.get(key)
        if old and old.sha256 == digest and old.status == "converted":
            continue
        if old and old.sha256 != digest and not replace:
            print(f"REFUSED {key}: differs from recorded SHA-256 (use --replace to accept the new file)")
            refused += 1
            continue
        raw_rel = Path("raw") / cat / p.name
        (PACK / raw_rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(p, PACK / raw_rel)
        status, outs, note = "converted", [], ""
        try:
            if cat == "fonts-dmg":
                status, outs, note = convert_font_dmg(PACK / raw_rel)
            elif cat == "fonts":
                status, outs, note = convert_font(PACK / raw_rel)
            elif cat == "icons":
                status, outs, note = convert_icon(PACK / raw_rel, name)
            elif cat == "wallpapers":
                status, outs, note = convert_wallpaper(PACK / raw_rel, name)
            elif cat == "sounds":
                status, outs, note = convert_sound(PACK / raw_rel, name)
            elif cat == "user-pictures":
                status, outs, note = convert_user_picture(PACK / raw_rel, name)
            elif cat == "symbols":
                d = PACK / "symbols" / f"{name}.svg"
                d.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(p, d)
                outs = [str(d)]
            # cursors/branding are used raw; cursors compiled below
        except subprocess.CalledProcessError as e:
            status, note = "failed", (e.stderr or str(e)).strip()[:200]
        entries[key] = Entry(cat, name, raw_rel.as_posix(), digest, status, outs, note)
        print(f"{status:9} {key}" + (f"  ({note})" if note else ""))
        imported += 1
    cursor_outs = build_cursor_theme(entries)
    for e in entries.values():
        if e.category in ("cursors", "xcursors") and cursor_outs:
            e.status = "converted"
    if any(e.category.startswith("fonts") and e.status == "converted" for e in entries.values()):
        print(f"fontconfig -> {write_fontconfig()}")
    save_manifest(entries)
    print(f"\n{imported} imported, {refused} refused, {duplicates} duplicates in the pack ignored (first by path wins), "
          f"{skipped} unrecognised files skipped. Run `shelf-assets check`.")
    return 1 if refused else 0


def required_symbols() -> set[str]:
    pat = re.compile(r"""(?:SFSymbol\s*\{[^}]*?\bname\s*:\s*|symbol\s*:\s*|sfSymbol\(\s*)["']([a-z0-9.]+)["']""", re.S)
    found = set()
    for ext in ("*.qml", "*.cpp", "*.h", "*.py"):
        for f in REPO.rglob(ext):
            if "build" in f.parts or ".git" in f.parts:
                continue
            found.update(pat.findall(f.read_text(encoding="utf-8", errors="ignore")))
    return found


def status_report(entries: dict[str, Entry]) -> dict:
    by_cat: dict[str, dict[str, Entry]] = {}
    for e in entries.values():
        by_cat.setdefault(e.category, {})[e.name] = e
    missing, warn, altered, pending = [], [], [], []
    # fonts: look at converted outputs + raw otf names
    font_files = [Path(o).name for e in entries.values() if e.category.startswith("fonts") for o in e.outputs]
    for fam, (req, rx) in FONT_FAMILIES.items():
        if not any(re.match(rx, f) for f in font_files):
            (missing if req else warn).append(f"font: {fam}")
    for c in CURSORS:
        names = by_cat.get("cursors", {})
        if not any(n == c or n.startswith(c + "-") for n in names):
            (missing if c in CURSOR_REQUIRED else warn).append(f"cursor: {c}")
    for table, cat in ((APP_ICONS, "icons"), (WALLPAPERS, "wallpapers"),
                       ({k: v[0] for k, v in SOUNDS.items()}, "sounds")):
        for name, req in table.items():
            if name not in by_cat.get(cat, {}):
                (missing if req else warn).append(f"{cat[:-1]}: {name}")
    for s in sorted(required_symbols()):
        if s not in by_cat.get("symbols", {}):
            warn.append(f"symbol: {s}")
    if not by_cat.get("branding"):
        warn.append("branding: apple logo (menu bar / boot)")
    for e in entries.values():
        f = PACK / e.raw
        if not f.exists():
            altered.append(f"{e.category}/{e.name}: raw file missing")
        elif sha256(f) != e.sha256:
            altered.append(f"{e.category}/{e.name}: SHA-256 changed since import")
        if e.status != "converted" and e.category not in ("branding", "symbols", "cursors"):
            pending.append(f"{e.category}/{e.name}: {e.status} {e.note}".rstrip())
    return {"pack": str(PACK), "missing_required": missing, "missing_optional": warn,
            "altered": altered, "pending": pending, "count": len(entries)}


def cmd_check(as_json: bool) -> int:
    r = status_report(load_manifest())
    if as_json:
        print(json.dumps(r, indent=2))
    else:
        print(f"Asset pack: {r['pack']} ({r['count']} items)")
        for title, key in (("MISSING (required, FOSS fallback in use)", "missing_required"),
                           ("Missing (optional)", "missing_optional"),
                           ("ALTERED", "altered"), ("Not converted", "pending")):
            if r[key]:
                print(f"\n{title}:")
                for x in r[key]:
                    print(f"  - {x}")
        if not any(r[k] for k in ("missing_required", "altered", "pending")):
            print("\nAll required assets present and converted.")
    return 1 if (r["missing_required"] or r["altered"]) else 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="shelf-assets", description="Shelf Apple asset pack tool")
    sub = ap.add_subparsers(dest="cmd", required=True)
    i = sub.add_parser("import"); i.add_argument("src", type=Path); i.add_argument("--replace", action="store_true")
    c = sub.add_parser("check"); c.add_argument("--json", action="store_true")
    sub.add_parser("symbols")
    ff = sub.add_parser("fetch-fonts", help="download SF Pro/Compact/Mono + New York from Apple and import them")
    ff.add_argument("dest", type=Path, nargs="?", default=HOME / "apple-assets" / "fonts")
    s = sub.add_parser("status"); s.add_argument("--json", action="store_true", default=True)
    a = ap.parse_args(argv)
    if a.cmd == "import":
        return cmd_import(a.src.expanduser(), a.replace)
    if a.cmd == "check":
        return cmd_check(a.json)
    if a.cmd == "fetch-fonts":
        return cmd_fetch_fonts(a.dest.expanduser())
    if a.cmd == "status":
        return cmd_check(True)
    if a.cmd == "symbols":
        for s_ in sorted(required_symbols()):
            print(s_)
        return 0
    return 2


if __name__ == "__main__":
    sys.exit(main())
