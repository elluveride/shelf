#!/usr/bin/env python3
"""Finder's menus, groups, tags, Rename Items, summary info and view options; Spotlight's file preview; TextEdit's tabs and print
sheet; Preview's search and printing; Activity Monitor's GPU History; Calculator's history; the menus of Shelf's own apps.
Real pointer and keyboard in a nested session, one capture each. Run like textedit-e2e.py:
  SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/apps-round-e2e.py [light|dark] [part...]" \\
  SHOT_APP_EXITS=1 SHOT_APP_WAIT=400 tools/dev/kwin-shot.sh build <out> light-run-appsround"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
parts = sys.argv[2:]
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL, ALT, SHIFT, META = 29, 56, 42, 125
SPACE, UP, DOWN, RIGHT = 57, 103, 108, 106
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
logs = {}


def chord(k, *mods, settle=0.6):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "key", k, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(settle)


def start(name, *args, match=None):
    log = open(f"{ui.OUT}/{mode}-{name}.log", "w")
    logs[name] = log.name
    p = subprocess.Popen([name, *map(str, args)], stderr=log, stdout=log)
    return p, ui.window(match or name.replace("shelf-", "org.shelf."), 20)


def stop(p):
    p.terminate()
    try:
        p.wait(5)
    except subprocess.TimeoutExpired:
        p.kill()
    time.sleep(0.5)


def shot(name):
    ui.capture(f"{name}-{mode}")


# ---- an exported menu bar (com.canonical.dbusmenu)
class Menu:
    def __init__(self, pid):
        import dbus
        bus = dbus.SessionBus()
        for owner in bus.list_names():
            if not owner.startswith(":") or dbus.Interface(bus.get_object("org.freedesktop.DBus", "/org/freedesktop/DBus"), "org.freedesktop.DBus").GetConnectionUnixProcessID(owner) != pid:
                continue
            for path in ("/MenuBar",):
                try:
                    self.api = dbus.Interface(bus.get_object(owner, path), "com.canonical.dbusmenu")
                    self.api.GetLayout(0, 1, [])
                    return
                except dbus.DBusException:
                    pass
        raise RuntimeError("no menu bar")

    def tree(self):
        self.api.AboutToShow(0)
        time.sleep(0.3)
        out = []

        def walk(node, path):
            ident, props, kids = node
            label = str(props.get("label", ""))
            if label:
                out.append((path + [label], int(ident), bool(props.get("enabled", True)), len(kids) > 0))
            for k in kids:
                walk(k, path + [label] if label else path)
        walk(self.api.GetLayout(0, -1, [])[1], [])
        return out

    def run(self, *path):
        for p, ident, enabled, _ in self.tree():
            if len(p) == len(path) and all(a == b or (b.endswith("*") and a.startswith(b[:-1])) for a, b in zip(p, path)):
                if not enabled:
                    return False
                self.api.Event(ident, "clicked", "", 0)
                time.sleep(0.9)
                return True
        return None


def names(d):
    return sorted(p.name for p in d.iterdir())


def finder():
    box = docs / "Season"
    box.mkdir()
    (box / "Meets").mkdir()
    (box / "Meets/plan.txt").write_bytes(b"x" * 250000)
    from PIL import Image
    for i in range(1, 4):
        Image.radial_gradient("L").resize((640, 400)).save(box / f"IMG_{i}.png")
    for n in ("Workout.txt", "Splits.txt"):
        (box / n).write_text("6 x 800\n")
    conf = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/finder.json"
    p, g = start("shelf-finder", box, match="Season")
    ui.check("Finder window", g is not None, g)
    time.sleep(1.5)
    m = Menu(p.pid)
    dead = [" > ".join(q) for q, _, on, _ in m.tree() if not on]
    print("greyed with nothing selected:", dead)
    x, y = g[0] + g[2] - 60, g[1] + g[3] - 40
    ui.click(x, y)
    ui.check("Group By Kind", m.run("View", "Group By", "Kind"))
    shot("finder-groups-icons")
    m.run("Edit", "Select All")
    m.run("File", "Tags", "Green")
    shot("finder-tags-icons")
    ui.check("tags are in the files", b"Green" in os.getxattr(box / "Workout.txt", "user.xdg.tags"))
    m.run("View", "as List")
    m.run("View", "Sort By", "Size")
    m.run("View", "Show Preview")
    m.run("View", "Show View Options")
    shot("finder-view-options")
    m.run("View", "Hide View Options")
    m.run("View", "Hide Preview")
    shot("finder-list-groups")
    time.sleep(0.6)
    ui.check("kept for this folder", json.loads(conf.read_text())["options"][box.as_uri()].get("groupBy") == "kind", conf.read_text())
    m.run("View", "Use Groups")
    m.run("View", "Sort By", "Name")
    m.run("Edit", "Select All")
    ui.check("Get Summary Info", m.run("File", "Get Summary Info"))
    time.sleep(1)
    shot("finder-summary")
    w = ui.window("Multiple Item Info")
    ui.check("summary window", w is not None, w)
    chord(17, CTRL)                                    # Cmd+W
    ui.check("closed by its shortcut", ui.window("Multiple Item Info", 0) is None)
    ui.click(g[0] + 400, g[1] + 20)
    m.run("Edit", "Select All")
    ui.check("Rename Items", m.run("File", "Rename 6 Items*"))
    ui.type_text("IMG")
    ui.key(ui.TAB)
    ui.type_text("Race")
    shot("finder-rename")
    ui.key(ui.RETURN, 1.0)
    ui.check("renamed", [n for n in names(box) if n.startswith("Race")] == ["Race_1.png", "Race_2.png", "Race_3.png"], names(box))
    chord(44, CTRL, settle=1.0)                        # Cmd+Z
    ui.check("undone", "IMG_1.png" in names(box), names(box))
    m.run("Edit", "Deselect All")
    ui.type_text("work")
    time.sleep(0.8)
    ui.check("Make Alias", m.run("File", "Make Alias"))
    ui.check("alias there", (box / "Workout.txt alias").is_symlink(), names(box))
    ui.check("Show Original", m.run("File", "Show Original"))
    ui.type_text("spl")
    time.sleep(0.8)
    ui.check("New Folder with Selection", m.run("File", "New Folder with Selection*"))
    ui.key(ui.RETURN)
    time.sleep(1)
    # Return keeps the new folder's own name: the field once held the name of the item that stood in that row before
    ui.check("moved in", (box / "New Folder With Items/Splits.txt").exists(), names(box))
    m.run("Edit", "Deselect All")
    ui.check("New Folder", m.run("File", "New Folder"))
    ui.key(ui.RETURN, 1.0)
    ui.check("untitled folder", (box / "untitled folder").is_dir() and (box / "Workout.txt").is_file(), names(box))
    m.run("Edit", "Deselect All")
    ui.type_text("work")
    time.sleep(0.8)
    ui.check("Delete Immediately asks", m.run("File", "Delete Immediately*"))
    shot("finder-delete")
    n = len(names(box))
    ui.key(ui.ESC)
    ui.check("Esc deletes nothing", len(names(box)) == n)
    m.run("View", "as Columns")
    m.run("View", "Use Groups")
    shot("finder-columns-groups")
    p2 = m.run("Go", "Recent Folders", "*")
    ui.check("Recent Folders", p2)
    stop(p)


def pages(texts):
    out, off = b"%PDF-1.7\n", []
    objs = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Count %d/Kids[%s]>>" % (len(texts), b" ".join(b"%d 0 R" % (4 + 2 * i) for i in range(len(texts)))),
            b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>"]
    for i, t in enumerate(texts):
        s = b"BT /F 14 Tf 60 720 Td 20 TL " + b" ".join(b"(%s) '" % line for line in t) + b" ET"
        objs += [b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Resources<</Font<</F 3 0 R>>>>/Contents %d 0 R>>" % (5 + 2 * i), b"<</Length %d>>stream\n%s\nendstream" % (len(s), s)]
    for i, o in enumerate(objs, 1):
        off.append(len(out))
        out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
    x = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1) + b"".join(b"%010d 00000 n \n" % o for o in off)
    return out + b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)


def preview():
    f = docs / "Training Book.pdf"
    f.write_bytes(pages([[b"Week %d" % i, b"Easy miles and strides." if i % 3 else b"Hill repeats, then easy miles. Hill again."] for i in range(1, 41)]))
    before = (f.read_bytes(), f.stat().st_mtime_ns, f.stat().st_ino)
    p, g = start("shelf-preview", f, match="Training Book")
    ui.check("Preview window", g is not None, g)
    time.sleep(1)
    chord(33, CTRL)                                    # Cmd+F
    ui.type_text("hill")
    time.sleep(1.2)
    shot("preview-search")
    ui.key(ui.RETURN)
    chord(34, CTRL)                                    # Cmd+G
    shot("preview-search-next")
    chord(25, CTRL, settle=2)                          # Cmd+P
    shot("preview-print")
    ui.key(ui.ESC)
    ui.check("the file wasn't touched", before == (f.read_bytes(), f.stat().st_mtime_ns, f.stat().st_ino))
    stop(p)


def textedit():
    a, b = docs / "Goals.txt", docs / "Log.txt"
    a.write_text("Sub 4:30 mile\n" * 4)
    b.write_text("Ran 6 miles\n" * 90)
    p, g = start("shelf-textedit", a, match="Goals.txt")
    ui.check("TextEdit window", g is not None, g)
    time.sleep(1)
    chord(20, CTRL, settle=1)                          # Cmd+T
    ui.type_text("warm up")
    shot("textedit-tabs")
    chord(25, CTRL, settle=2)                          # Cmd+P
    shot("textedit-print")
    ui.key(ui.ESC)
    stop(p)


def spotlight():
    (docs / "Zebra Notes.txt").write_text("Interval session\n6 x 800 at mile pace\n" * 6)
    # no index in a throwaway home: the caller puts a stand-in baloosearch6 on the shell's PATH that names this file
    ui.shell("ShowSpotlight", "zebra")
    time.sleep(2.5)
    shot("spotlight-results")
    chord(21, CTRL, settle=1.2)                        # Cmd+Y
    shot("spotlight-preview")
    ui.shell("CloseAll")
    time.sleep(0.8)


def activity():
    p, g = start("shelf-activity-monitor", match="Activity Monitor")
    ui.check("Activity Monitor window", g is not None, g)
    time.sleep(4)
    chord(5, CTRL, settle=2.5)                         # Cmd+4
    ui.check("GPU History opens", ui.window("GPU History") is not None)
    shot("activity-gpu")
    chord(17, CTRL)
    ui.check("Cmd+W closes it", ui.window("GPU History", 0) is None)
    ui.click(g[0] + 400, g[1] + 200)
    chord(17, CTRL, settle=1.5)
    ui.check("Cmd+W closes Activity Monitor", p.poll() is not None or ui.window("Activity Monitor", 0) is None)
    stop(p)


def calculator():
    p, g = start("shelf-calculator", match="Calculator")
    ui.check("Calculator window", g is not None, g)
    time.sleep(1)
    ui.type_text("12x3")
    ui.key(ui.RETURN)
    ui.type_text("7-2")
    ui.key(ui.RETURN)
    ui.click(g[0] + 110, g[1] + 26, 1.0)
    w = ui.window("Calculator")
    ui.check("the sidebar button shows the history", w[2] > g[2] + 100, w)
    shot("calculator-history")
    ui.click(w[0] + 100, w[1] + 52 + 46 + 23)          # 12 x 3 = 36
    ui.type_text("x2")
    ui.key(ui.RETURN)
    shot("calculator-reused")                          # 36 x 2 = 72
    ui.click(w[0] + 174, w[1] + 26, 1.0)
    ui.check("and hides it", ui.window("Calculator")[2] == g[2], ui.window("Calculator"))
    stop(p)


def menus():
    """Each menu of the apps without a menu bar of their own, opened."""
    for name, match, count in (("shelf-calculator", "Calculator", 4), ("shelf-activity-monitor", "Activity Monitor", 4), ("shelf-appstore", "App Store", 4),
                               ("shelf-settings", "System Settings", 4)):
        p, g = start(name, match=match)
        ui.check(match, g is not None, g)
        time.sleep(2)
        for i in range(1, 2 + count):
            ui.shell("OpenMenuAt", i)
            time.sleep(0.6)
            shot(f"menu-{name[6:]}-{i}")
            ui.shell("CloseAll")
            time.sleep(0.3)
        stop(p)


ui.hold_pointer()
time.sleep(3)
for part in (finder, preview, textedit, spotlight, activity, calculator, menus):
    if parts and part.__name__ not in parts:
        continue
    try:
        part()
    except Exception as e:  # noqa: BLE001: the next part still tells something
        ui.check(part.__name__, False, repr(e))
        shot(f"broken-{part.__name__}")
        subprocess.run(["pkill", "-x", "shelf-finder|shelf-preview|shelf-textedit|shelf-calculator"], check=False)
for name, path in logs.items():
    bad = sorted({line for line in open(path, encoding="utf-8", errors="replace") if any(w in line for w in ("TypeError", "ReferenceError", "Unable to assign", "is not a type", "Cannot assign", "Binding loop"))})
    ui.check(f"{name}: no QML errors", not bad, "".join(bad)[:900])
ui.finish()
