#!/usr/bin/env python3
"""List everything in Shelf that shows an icon, what it resolves to, and what is wrong with it.

    tools/dev/icon-audit.py [--build build] [--json FILE] [--all] [--sheets DIR]

Exit code 1 when anything a user can see is generic, missing, blurry, wrong, Breeze-looking or shares its icon with
another app. --all prints every row, --sheets renders contact sheets (light and dark) of apps, files, folders,
settings and symbols. The answers come from build/bin/shelf-icon-probe, i.e. from the code the shell itself runs
(shelfkit/src/icons.h). docs/icons.md explains how to give something an icon.

What is covered: installed .desktop apps (hidden ones too: they show up in notifications, Force Quit, the menu bar,
Activity Monitor), app ids of open windows (--windows, asks KWin), every MIME type and extension of shared-mime-info,
folders, drives, network places, every symbol and app icon named in the sources (Settings panes, menus, Spotlight,
Control Center, status items, Jarvis, App Store), and the icon names senders of notifications use.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HOME = Path.home()
DATA_DIRS = [Path(os.environ.get("XDG_DATA_HOME") or HOME / ".local/share"),
             *[Path(p) for p in (os.environ.get("XDG_DATA_DIRS") or "/usr/local/share:/usr/share").split(":") if p]]
for extra in (HOME / ".local/share/flatpak/exports/share", Path("/var/lib/flatpak/exports/share"), Path("/usr/share")):
    if extra not in DATA_DIRS:
        DATA_DIRS.append(extra)

DOCK_MAX = 256      # the Dock's largest tile (128 pt) at 2x: a smaller picture is enlarged there
SMALL_MAX = 64      # alerts and lists, where hidden helpers show up

# Shelf's own apps: a wrong icon here is a bug even if it is a nice one
EXPECTED = {
    "org.shelf.finder": "finder", "org.shelf.settings": "system-settings", "org.shelf.terminal": "terminal",
    "org.shelf.preview": "preview", "org.shelf.activitymonitor": "activity-monitor", "org.shelf.appstore": "app-store",
    "org.shelf.calculator": "calculator", "org.shelf.screenshot": "screenshot", "org.shelf.jarvis": "jarvis",
    "org.shelf.setupassistant": "setup-assistant",
    "org.shelf.textedit": "textedit", "org.shelf.archiveutility": "archive-utility",
    "org.shelf.music": "music", "org.shelf.phone": "phone", "org.shelf.messages": "messages", "org.shelf.phonemirroring": "phone-mirroring",
}
# Only exists at 216 px (Dark style): sharp in the Dock up to 108 pt on a 2x display and 216 pt on a 1x one
SMALL_ART = {"trash-empty", "trash-full"}
# Two entries for one thing: the same icon is right
SAME_THING = [{"finder", "org.shelf.finder"}]

NOTIFICATION_ICONS = """dialog-information dialog-warning dialog-error dialog-question dialog-password audio-volume-high
audio-volume-muted battery battery-low battery-caution network-wired network-wireless network-disconnect bluetooth printer
drive-harddisk drive-removable-media media-optical camera-photo camera-web input-keyboard input-mouse input-gaming phone
smartphone software-update-available system-software-update system-reboot mail-unread x-office-calendar folder user-trash
preferences-system preferences-desktop-notification security-high help-browser help-donate web-browser
applications-games applications-internet applications-multimedia applications-office applications-graphics
applications-development applications-education applications-science applications-system applications-utilities
utilities-terminal accessories-text-editor accessories-calculator image-viewer internet-mail""".split()

PLACES = [("Home", str(HOME), "user-home"), ("Computer", "/", "drive-harddisk")]
PLACES += [(n, str(HOME / n), "inode-directory") for n in
           ("Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos", "Public", "Templates", "Applications")]
PLACES += [(p, p, "inode-directory") for p in
           ("/usr/share/applications", "/usr/bin", "/usr/share/fonts", "/etc", "/home", "/tmp", "/var/log", "/mnt", "/run/media/user/USB")]
PLACES += [("network: " + n, "", n) for n in ("network-server", "network-workgroup", "folder-remote", "folder-network")]
PLACES += [("drive: " + n, "", n) for n in ("drive-harddisk", "drive-removable-media", "drive-removable-media-usb", "drive-optical",
                                            "media-optical", "media-flash", "media-flash-sd-mmc")]
PLACES += [("place: " + n, "", n) for n in ("user-trash", "user-trash-full", "user-desktop", "folder-download", "folder-cloud")]
PLAIN_FOLDER_OK = {"inode-directory"}

EXTRA_FILES = """photo.png photo.jpg photo.heic photo.webp drawing.svg scan.tiff raw.cr3 art.psd art.kra song.mp3 song.flac song.m4a
mix.m3u clip.mp4 clip.mkv clip.webm subs.srt notes.txt notes.md letter.docx letter.odt letter.rtf sheet.xlsx sheet.ods table.csv
talk.pptx talk.odp book.epub comic.cbz paper.pdf page.html style.css app.js app.ts data.json data.yaml data.xml conf.toml
settings.ini main.py main.c main.cpp main.rs Main.java main.go script.sh script.fish run.bat Makefile CMakeLists.txt Dockerfile
PKGBUILD LICENSE README .gitignore fix.patch app.log archive.zip archive.tar.gz archive.7z archive.rar archive.tar.zst
disk.iso disk.dmg disk.img vm.qcow2 pkg.deb pkg.rpm shelf-1.0.pkg.tar.zst app.AppImage app.flatpakref app.apk lib.jar setup.exe
lib.so prog font.ttf font.otf font.woff2 event.ics card.vcf mail.eml cert.pem key.gpg db.sqlite film.torrent link.url model.stl
model.blend map.gpx rom.nes save.sav old.bak dl.part core.bin tex.tex lang.po""".split()


# ---------------------------------------------------------------- the inventory
def desktop_entries() -> list[dict]:
    seen, out = set(), []
    for d in DATA_DIRS:
        base = d / "applications"
        for f in sorted(base.rglob("*.desktop")) if base.is_dir() else []:
            app = str(f.relative_to(base))[:-8].replace("/", "-")
            if app in seen:
                continue
            seen.add(app)
            text = f.read_text(encoding="utf-8", errors="ignore")
            m = re.search(r"^\[Desktop Entry\]\s*$(.*?)(?=^\[|\Z)", text, re.S | re.M)
            if not m:
                continue
            kv = dict(re.findall(r"^([A-Za-z-]+)\s*=\s*(.*?)\s*$", m[1], re.M))
            if kv.get("Type", "Application") != "Application" or kv.get("Hidden") == "true":
                continue
            only, never = kv.get("OnlyShowIn", ""), kv.get("NotShowIn", "")
            shown = kv.get("NoDisplay") != "true" and "KDE" not in never.split(";") and (not only or "KDE" in only.split(";"))
            out.append({"kind": "app", "label": kv.get("Name", app), "id": app, "icon": kv.get("Icon", ""),
                        "wm": kv.get("StartupWMClass", ""), "visible": shown})
    return out


def kwin_windows() -> list[dict]:
    """App ids of the windows open right now (read-only: KWin's own window list)."""
    def kwin(path: str, method: str, arg: str) -> str:
        return subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", path, "--method", method, arg],
                              capture_output=True, text=True, timeout=5).stdout
    ids = set()
    try:
        for uuid in re.findall(r"'\d+_(\{[0-9a-f-]+\})'", kwin("/WindowsRunner", "org.kde.krunner1.Match", "")):
            info = kwin("/KWin", "org.kde.KWin.getWindowInfo", uuid)
            found = {k: v for k, v in re.findall(r"'(desktopFile|resourceClass)': <'([^']*)'>", info)}
            ids.add(found.get("desktopFile") or found.get("resourceClass") or "")
    except (OSError, subprocess.TimeoutExpired):
        pass
    return [{"kind": "app", "label": "window " + i, "id": i, "icon": i, "wm": i, "visible": True, "window": True} for i in sorted(ids - {""})]


def files() -> list[dict]:
    rows = [{"kind": "doc", "label": n, "file": n, "mime": "", "visible": True} for n in EXTRA_FILES if n != "prog"]
    rows.append({"kind": "doc", "label": "a program", "file": "prog", "mime": "application/x-pie-executable", "visible": True})
    globs = next((d / "mime/globs2" for d in DATA_DIRS if (d / "mime/globs2").exists()), None)
    by_mime: dict[str, list[str]] = defaultdict(list)
    if globs:
        for line in globs.read_text(encoding="utf-8").splitlines():
            parts = line.split(":")
            if not line.startswith("#") and len(parts) >= 3:
                by_mime[parts[1]].append(parts[2])
        types = globs.parent / "types"
        for t in types.read_text().split() if types.exists() else []:
            by_mime.setdefault(t, [])
    for mime, pats in sorted(by_mime.items()):
        if mime.startswith(("inode/", "x-content/", "x-scheme-handler/", "all/", "multipart/")):
            continue
        plain = [p[2:] for p in pats if re.fullmatch(r"\*\.[\w.+-]+", p)]
        for ext in plain or [""]:
            rows.append({"kind": "doc", "label": f"{mime} {('.' + ext) if ext else ''}".strip(), "file": "file." + ext if ext else "file",
                         "mime": mime, "visible": True, "common": False})
    return rows


SURFACES = [
    ("Settings", "apps/settings/"), ("Setup Assistant", "apps/setup-assistant/"), ("Finder", "apps/finder/"), ("Open/Save panels", "portal/"),
    ("App Store", "apps/appstore/"), ("Phone", "apps/phone/"), ("Jarvis", "apps/jarvis/"), ("Jarvis", "agent/"), ("Menus", "shell/menubar/"),
    ("Spotlight", "shell/spotlight/"), ("Control Center", "shell/controlcenter/"), ("Control Center", "shell/backend/cclayout"),
    ("Notifications", "shell/notifications/"), ("Widgets", "shell/desktop/"), ("Shell", "shell/"), ("Preview", "apps/preview/"),
    ("Screenshot", "apps/screenshot/"), ("Quick Look", "apps/quicklook/"), ("Other apps", "apps/"), ("ShelfKit", "shelfkit/"),
]
# places in the sources that take a symbol name
SYMBOL_AT = re.compile(r"""(?:\b(?:symbol|sfSymbol|glyph|icon|statusIcon|symbolName)\s*[:=(]|SFSymbol\s*\{[^}]*?\bname\s*:|\bglyph\w*\(|\{u"(?:symbol|glyph|icon)"_s,)"""
                       r"""((?:[^"'\n;,{}]*["'][^"'\n]*["'])+)""", re.S)
STRING = re.compile(r"""["']([a-z0-9]+(?:[.-][a-z0-9]+)*)["']""")


def symbols() -> list[dict]:
    known: set[str] = set()
    for f in ("names.json", "aliases.json"):      # not in a checkout without Apple's files
        if (REPO / "apple-assets/symbols" / f).exists():
            known |= set(json.loads((REPO / "apple-assets/symbols" / f).read_text()))
    known |= {p.stem for p in (REPO / "shelfkit/symbols").glob("*.svg")}
    used: dict[tuple[str, str], str] = {}
    for top in ("apps", "shell", "portal", "shelfkit", "agent"):
        for ext in ("*.qml", "*.js", "*.cpp", "*.h", "*.py"):
            for f in sorted((REPO / top).rglob(ext)):
                rel = str(f.relative_to(REPO))
                if "/tests/" in rel or "/build/" in rel:
                    continue
                text = f.read_text(encoding="utf-8", errors="ignore")
                surface = next(n for n, p in SURFACES if rel.startswith(p))
                for m in STRING.finditer(text):
                    if "." in m[1] and m[1] in known:
                        used.setdefault((surface, m[1]), rel)
                if ext in ("*.qml", "*.js"):
                    for m in SYMBOL_AT.finditer(text):
                        for s in STRING.finditer(m[1]):
                            before = m[1][:s.start()].rstrip()
                            if before.endswith(("===", "!==", "==", "!=")):      # a comparison, not a name
                                continue
                            used.setdefault((surface, s[1]), rel)
    return [{"kind": "symbol", "label": f"{surface}: {name}", "name": name, "surface": surface, "where": where, "visible": True}
            for (surface, name), where in sorted(used.items())]


def inventory(windows: bool) -> list[dict]:
    rows = desktop_entries()
    if windows:
        rows += kwin_windows()
    rows += [{"kind": "folder", "label": n, "path": p, "icon": i, "visible": True} for n, p, i in PLACES]
    rows += [{"kind": "name", "label": "notification " + n, "name": n, "visible": True} for n in NOTIFICATION_ICONS]
    rows += [{"kind": "name", "label": n, "name": n, "visible": True} for n in ("apps", "trash-empty", "trash-full", "downloads-stack")]
    return rows + files() + symbols()


# ---------------------------------------------------------------- the answers
class Probe:
    def __init__(self, build: Path):
        exe = build / "bin/shelf-icon-probe"
        if not exe.exists():
            sys.exit(f"{exe} is missing: build the project first")
        env = {**os.environ, "QT_QPA_PLATFORM": "offscreen", "XDG_DATA_DIRS": ":".join(str(d) for d in DATA_DIRS[1:])}
        self.p = subprocess.Popen([str(exe)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)

    def ask(self, q: dict) -> dict:
        assert self.p.stdin and self.p.stdout
        self.p.stdin.write(json.dumps(q) + "\n")
        self.p.stdin.flush()
        return json.loads(self.p.stdout.readline())

    def close(self) -> None:
        assert self.p.stdin and self.p.stdout
        self.p.stdin.close()
        self.p.wait(10)
        self.p.stdout.close()


def judge(row: dict, a: dict) -> list[str]:
    bad = []
    kind, source = row["kind"], a.get("source")
    if kind == "symbol":
        # QML's `icon:` names app icons too ("finder" in an alert)
        return [] if source != "missing" or a.get("app") else ["missing"]
    if kind == "doc":
        # shared-mime-info lists hundreds of types nobody meets; those may keep the plain sheet with their extension
        return ["generic"] if source == "generic" and row.get("common", True) else []
    if source == "letter":
        bad.append("generic")
    if source == "theme":
        if "/breeze" in a["file"] or "/Adwaita" in a["file"]:
            bad.append("breeze")
        limit = DOCK_MAX if row["visible"] and kind == "app" else SMALL_MAX
        if 0 < a["pixels"] < limit:
            bad.append("blurry")
    if source == "pack" and 0 < a["pixels"] < DOCK_MAX and a["name"] not in SMALL_ART:
        bad.append("blurry")
    if kind == "app" and row["id"] in EXPECTED and a["name"] != EXPECTED[row["id"]]:
        bad.append("wrong")
    if kind == "folder" and a["name"] == "folder" and row["icon"] not in PLAIN_FOLDER_OK:
        bad.append("generic")
    if kind == "folder" and row["label"] in ("Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos") and a["name"] == "folder":
        bad.append("generic")
    return bad


def audit(rows: list[dict], probe: Probe) -> None:
    for r in rows:
        a = probe.ask({k: r[k] for k in ("kind", "id", "icon", "wm", "path", "file", "mime", "name") if k in r})
        if r["kind"] == "symbol" and a["source"] == "missing":
            look = probe.ask({"kind": "name", "name": r["name"]})
            a["app"] = look["source"] != "letter"
        r["is"], r["bad"] = a, judge(r, a)
        if a["source"] == "pack":       # the Dark style has its own art
            look = probe.ask({**{k: r[k] for k in ("kind", "id", "icon", "wm", "path", "name") if k in r}, "dark": True})
            r["bad"] += [b for b in judge(r, look) if b not in r["bad"]]
    by_icon = defaultdict(list)
    for r in rows:
        if r["kind"] == "app" and r["visible"] and not r.get("window"):
            by_icon[r["is"]["name"]].append(r)
    for same in by_icon.values():
        ids = {r["id"] for r in same}
        if len(ids) > 1 and not any(ids <= s for s in SAME_THING):
            for r in same:
                r["bad"].append("duplicate")


# ---------------------------------------------------------------- output
def describe(r: dict) -> str:
    a = r["is"]
    if r["kind"] == "symbol":
        return {"sf": "SF symbol", "shelf": "Shelf's drawing"}.get(a["source"], "app icon" if a.get("app") else "-") + f"  ({r['where']})"
    if r["kind"] == "doc":
        return "document: " + a["type"]
    extra = f", {a['treatment']}, {a['pixels'] or 'vector'}" if a["source"] == "theme" else ""
    return f"{a['source']}: {a['name'] if a['source'] != 'theme' else a['file']}{extra}"


def sheets(rows: list[dict], probe: Probe, out: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont
    out.mkdir(parents=True, exist_ok=True)
    font_file = HOME / ".local/share/fonts/shelf/SF-Pro-Text-Regular.otf"
    font = ImageFont.truetype(str(font_file), 11) if font_file.exists() else ImageFont.load_default()
    apps = [r for r in rows if r["kind"] == "app"]
    groups = {
        "apps": [r for r in apps if r["visible"]],
        "apps-hidden": [r for r in apps if not r["visible"]],
        "notifications": [r for r in rows if r["kind"] == "name"],
        "files": [r for r in rows if r["kind"] == "doc" and r.get("common", True)],
        "folders": [r for r in rows if r["kind"] == "folder"],
        "settings": [r for r in rows if r["kind"] == "symbol" and r["surface"] in ("Settings", "Setup Assistant")],
        "menus": [r for r in rows if r["kind"] == "symbol" and r["surface"] in ("Menus", "Finder", "Open/Save panels")],
        "shell": [r for r in rows if r["kind"] == "symbol" and r["surface"] not in ("Settings", "Setup Assistant", "Menus", "Finder", "Open/Save panels")],
    }
    tmp = out / ".cell.png"
    for name, group in groups.items():
        group = [r for r in group if not (r["kind"] == "symbol" and r["is"].get("app"))]
        for dark in (False, True):
            symbol = bool(group) and group[0]["kind"] == "symbol"
            icon, cell_w, cell_h = (40, 104, 74) if symbol else (96, 128, 134)
            cols = 12 if symbol else 10
            lines = -(-len(group) // cols)
            sheet = Image.new("RGB", (cols * cell_w + 20, lines * cell_h + 20), "#1e1e1e" if dark else "#f5f5f7")
            draw = ImageDraw.Draw(sheet)
            for i, r in enumerate(group):
                q = {k: r[k] for k in ("kind", "id", "icon", "wm", "path", "file", "mime", "name") if k in r}
                probe.ask({**q, "px": icon * 2, "dark": dark, "full": r["kind"] == "folder", "out": str(tmp)})
                with Image.open(tmp) as im:
                    pic = im.convert("RGBA").resize((icon, icon), Image.Resampling.LANCZOS)
                x, y = 10 + i % cols * cell_w, 10 + i // cols * cell_h
                sheet.paste(pic, (x + (cell_w - icon) // 2, y + 4), pic)
                text = r["name"] if symbol else r["label"]
                while draw.textlength(text, font=font) > cell_w - 6 and len(text) > 4:
                    text = text[:-2].rstrip("…") + "…"
                draw.text((x + (cell_w - draw.textlength(text, font=font)) / 2, y + icon + 10), text, font=font,
                          fill="#e6e6e6" if dark else "#1d1d1f")
            sheet.save(out / f"{name}-{'dark' if dark else 'light'}.png")
    tmp.unlink(missing_ok=True)
    print(f"contact sheets in {out}")


def summary(rows: list[dict]) -> dict:
    s: dict = {"total": len(rows), "problems": 0, "hidden_problems": 0, "by_problem": defaultdict(int), "automatic": []}
    for r in rows:
        if r["bad"]:
            s["problems" if r["visible"] else "hidden_problems"] += 1
            for b in r["bad"]:
                s["by_problem"][b] += 1
        if r["kind"] == "app" and r["is"]["source"] in ("theme", "letter"):
            s["automatic"].append(r["id"])
    s["by_problem"] = dict(s["by_problem"])
    return s


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=Path, default=REPO / "build")
    ap.add_argument("--json", type=Path)
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--windows", action="store_true", help="also check the windows open right now")
    ap.add_argument("--sheets", type=Path)
    a = ap.parse_args()
    rows = inventory(a.windows)
    probe = Probe(a.build)
    audit(rows, probe)
    kinds = defaultdict(lambda: [0, 0])
    for r in rows:
        kinds[r["kind"]][0] += 1
        kinds[r["kind"]][1] += bool(r["bad"])
        if a.all or r["bad"]:
            print(f"{','.join(r['bad']) or 'ok':18} {r['kind']:7} {'' if r['visible'] else '(hidden) '}{r['label'][:60]:60} {describe(r)}")
    names = {"app": "apps", "folder": "folders, drives, places", "name": "notification and Dock icons", "doc": "file types", "symbol": "symbols"}
    print()
    for k, (n, bad) in kinds.items():
        print(f"{names[k]:30} {n:5}   {bad} with problems")
    s = summary(rows)
    if s["automatic"]:
        print("made automatically from the app's own icon: " + ", ".join(s["automatic"]))
    if a.json:
        a.json.write_text(json.dumps({"summary": s, "rows": rows}, indent=1))
    if a.sheets:
        sheets(rows, probe, a.sheets)
    probe.close()
    return 1 if s["problems"] or s["hidden_problems"] else 0


if __name__ == "__main__":
    sys.exit(main())
