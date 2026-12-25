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
                    self.api.GetLayout(0, 1, dbus.Array([], signature="s"))   # a test plugin has a connection of its own, without a menu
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


def modes():
    """Calculator: Scientific and Programmer, by keyboard and by pointer. (tools/dev/uitree says what it shows)"""
    subprocess.run(["bash", str(Path(__file__).parent / "uitree/build.sh"), f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
    os.environ.update(QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
    p, g = start("shelf-calculator", "--c-locale", match="Calculator")
    ui.check("Basic", g is not None and g[2:] == [230, 408], g)
    time.sleep(1)
    shot("calculator-basic")

    def shown(t):
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_calculator", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
        return t in [x for w in json.loads(json.loads(r.stdout)["data"][0]) for x in w["texts"]]

    ui.type_text("12.5")
    chord(3, CTRL, settle=1.0)                         # Cmd+2
    w = ui.window("Calculator")
    ui.check("Scientific is wider", w[2:] == [230 + 6 * 54, 408], w)
    ui.check("the number came along", shown("12.5"))
    key = lambda c, r, rows=5: (w[0] + 10 + c * 54 + 24, w[1] + w[3] - 11 - (rows - r) * 54 + 6 + 24)
    ui.type_text("c30")
    ui.click(*key(1, 3))                               # sin
    ui.check("sin 30 by a click", shown("0.5"))
    ui.click(*key(0, 1))                               # 2nd
    shot("calculator-scientific-2nd")
    ui.click(*key(1, 3))
    ui.check("and back with 2nd", shown("30"))
    ui.click(*key(0, 1))
    ui.key(ui.ESC)
    ui.pointer("keydown", 42, "key", 10, "keyup", 42)  # (
    ui.type_text("1")
    ui.pointer("keydown", 42, "key", 13, "keyup", 42)  # +
    ui.type_text("2")
    ui.pointer("keydown", 42, "key", 11, "key", 9, "keyup", 42)   # ) *
    ui.type_text("0.1")
    shot("calculator-scientific")
    ui.key(ui.RETURN)
    ui.check("(1 + 2) x 0.1", shown("0.3"))
    chord(4, CTRL, settle=1.0)                         # Cmd+3
    w = ui.window("Calculator")
    ui.check("Programmer", w[2:] == [230 + 3 * 54, 408 + 54 + 100], w)
    ui.type_text("c200")
    ui.click(w[0] + w[2] - 10 - 22, w[1] + w[3] - 11 - 6 * 54 + 6 - 100 + 6 + 12)   # base 16
    ui.check("200 in base 16", shown("0xC8"))
    ui.type_text("f")
    ui.check("typed F", shown("0xC8F"))
    shot("calculator-programmer")
    ui.click(w[0] + w[2] - 10 - 10, w[1] + w[3] - 11 - 6 * 54 + 6 - 100 + 40 + 28 + 10)   # near bit 0
    shot("calculator-programmer-bit")
    stop(p)
    p, w = start("shelf-calculator", "--c-locale", match="Calculator")
    ui.check("it opens in the mode it was left in", w[3] == 562, w)
    ui.click(w[0] + w[2] - 26, w[1] + 26, 0.8)
    shot("calculator-modes")
    ui.key(ui.ESC)
    chord(2, CTRL, settle=1.0)
    ui.check("Basic again", ui.window("Calculator")[2:] == [230, 408], ui.window("Calculator"))
    stop(p)
    del os.environ["QT_QPA_GENERIC_PLUGINS"]


def convert():
    """Calculator's Convert by keyboard and pointer: miles to kilometres, the swap, the unit menu, a currency without a network."""
    subprocess.run(["bash", str(Path(__file__).parent / "uitree/build.sh"), f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
    os.environ.update(QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""),
                      https_proxy="http://127.0.0.1:9", http_proxy="http://127.0.0.1:9", QT_LINUX_ACCESSIBILITY_ALWAYS_ON="1")
    import a11y
    p, g = start("shelf-calculator", "--c-locale", match="Calculator")
    time.sleep(1)

    def texts():
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_calculator", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
        return [x for w in json.loads(json.loads(r.stdout)["data"][0]) for x in w["texts"]]

    def tap(name, settle=0.8):
        b, w = a11y.find("shelf-calculator", name), ui.window("Calculator")
        ui.check(f"{name!r} can be pressed", b is not None, b)
        if b:
            ui.click(w[0] + b[0] + b[2] / 2, w[1] + b[1] + b[3] / 2, settle)
    tap("Mode")
    shot("convert-menu")
    for _ in range(4):                                 # past the separator; Convert is the last
        ui.key(DOWN, 0.15)
    ui.key(ui.RETURN, 1.2)
    ui.type_text("26.2")
    time.sleep(0.4)
    shot("convert-length")
    ui.check("26.2 mi in km", any(t.startswith("42.16") for t in texts()), texts())
    tap("Swap units")
    ui.check("26.2 km in mi", any(t.startswith("16.27") for t in texts()), texts())
    tap("Kilometers")
    shot("convert-units")
    ui.type_text("met")                                # Meters
    ui.key(ui.RETURN, 0.8)
    ui.check("26.2 m in mi", any(t.startswith("0.0162") for t in texts()), texts())
    tap("Meters")
    ui.key(105, 0.2)                                   # to the categories
    ui.type_text("cur")
    time.sleep(1.5)
    shot("convert-currency-menu")
    ui.key(ui.RETURN, 0.4)
    ui.key(ui.RETURN, 2.0)
    shot("convert-currency-offline")
    ui.check("says that it needs the internet", any("internet" in t.lower() for t in texts()), texts())
    print("controls:", [(t[1], t[2]) for t in a11y.controls("shelf-calculator")][:40])
    stop(p)
    del os.environ["QT_QPA_GENERIC_PLUGINS"]


def arrange():
    """Finder: icons moved by hand, Clean Up, Clean Up By, Redo, Hide Sidebar, Smart Folders, Help."""
    box = docs / "Desk"
    box.mkdir()
    for i, n in enumerate(("Alpha.txt", "Beta.txt", "Gamma.md", "Delta.txt", "Epsilon.md")):
        (box / n).write_text("x" * (10 * i + 1))
    conf = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/finder.json"
    saved = lambda: (time.sleep(0.7), json.loads(conf.read_text()))[1]
    p, g = start("shelf-finder", box, match="Desk")
    ui.check("Finder window", g is not None, g)
    time.sleep(1.5)
    m = Menu(p.pid)
    labels = {q[-1]: on for q, _, on, _ in m.tree() if q[0] in ("Edit", "View", "Help", "File")}
    ui.check("no Cut", "Cut" not in labels)
    ui.check("Redo, Clean Up greyed until there is something", labels["Redo"] is False and labels["Clean Up"] is False, labels)
    ui.check("Help is there", labels["Finder Help"])
    x0, y0 = g[0] + 158 + 70, g[1] + 52 + 50           # the first icon
    shot("finder-inorder")
    ui.pointer("move", x0, y0, "wait", 100, "down", "wait", 100, "move", x0 + 10, y0 + 10, "wait", 100, "move", x0 + 200, y0 + 160, "wait", 100, "move", x0 + 233, y0 + 187, "wait", 300, "up")
    time.sleep(1.2)
    spots = saved().get("places", {}).get(box.as_uri(), {})
    ui.check("a dragged icon stays where it is let go", len(spots) == 5, spots)
    ui.check("and its file where it was", names(box) == ["Alpha.txt", "Beta.txt", "Delta.txt", "Epsilon.md", "Gamma.md"], names(box))
    m.run("Edit", "Deselect All")
    shot("finder-moved")
    ui.check("Clean Up", m.run("View", "Clean Up"))
    clean = saved()["places"][box.as_uri()]
    ui.check("lines them up", clean != spots and len({tuple(v) for v in clean.values()}) == 5, clean)
    shot("finder-cleanup")
    ui.check("Clean Up By Size", m.run("View", "Clean Up By", "Size"))
    now = saved()
    ui.check("in order again", box.as_uri() not in now["places"] and now["options"][box.as_uri()]["sortRole"] == "size", now)
    shot("finder-cleanup-by")
    # redo by keyboard and menu
    ui.type_text("alpha")
    time.sleep(0.9)
    ui.check("Duplicate", m.run("File", "Duplicate"))
    time.sleep(1)
    chord(44, CTRL, settle=1.5)
    ui.check("undone", "Alpha copy.txt" not in names(box), names(box))
    ui.check("the menu says what comes back", any(q[-1] == "Redo Duplicate" and on for q, _, on, _ in m.tree()))
    chord(44, CTRL, SHIFT, settle=1.5)
    ui.check("redone", "Alpha copy.txt" in names(box), names(box))
    ui.check("Hide Sidebar", m.run("View", "Hide Sidebar"))
    shot("finder-nosidebar")
    ui.check("kept", saved()["showSidebar"] is False)
    chord(31, CTRL, ALT)
    ui.check("the keys bring it back", saved()["showSidebar"] is True)
    # a search in this folder, kept
    ui.check("New Smart Folder", m.run("File", "New Smart Folder"))
    ui.type_text("alpha")
    time.sleep(1.5)
    shot("finder-search")
    ui.click(g[0] + 158 + 150, g[1] + 52 + 17)         # this folder instead of This Mac
    time.sleep(1)
    ui.click(g[0] + g[2] - 30, g[1] + 52 + 17, 0.8)    # Save
    shot("finder-smart-sheet")
    ui.type_text("Greek")
    ui.key(ui.RETURN, 1.5)
    shot("finder-smart")
    kept = saved().get("smartFolders", [])
    ui.check("the smart folder is kept", len(kept) == 1 and kept[0].startswith("smart:/Greek?"), kept)
    ui.check("and open", ui.window("Greek", 2) is not None)
    ui.check("Finder Help", m.run("Help", "Finder Help"))
    ui.check("opens", ui.window("Finder Help", 5) is not None)
    shot("finder-help")
    chord(17, CTRL)
    ui.check("Cmd+W closes it", ui.window("Finder Help", 0) is None)
    stop(p)


def through():
    """A click on a context menu belongs to the menu, not to the file under it."""
    box = docs / "Many"
    box.mkdir()
    for i in range(24):
        (box / f"File {i:02d}.txt").write_text(str(i))
    subprocess.run(["bash", str(Path(__file__).parent / "uitree/build.sh"), f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
    os.environ.update(QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
    p, g = start("shelf-finder", box, match="Many")
    time.sleep(1.5)

    def find(name):
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_finder", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
        found = [c for w in json.loads(json.loads(r.stdout)["data"][0]) for c in w["controls"] if c["name"].endswith(name)]
        return found[-1] if found else None       # a menu lies over the rest: last
    ui.pointer("move", g[0] + 158 + 70, g[1] + 100, "wait", 80, "click", "right")
    time.sleep(0.8)
    shot("finder-context")
    c = find("Duplicate")
    ui.check("the menu is there", c is not None, c)
    ui.click(g[0] + c["x"] + 60, g[1] + c["y"] + c["height"] / 2, 1.5)
    ui.check("the file the menu was for is duplicated", "File 00 copy.txt" in names(box) and len(names(box)) == 25, names(box))
    ui.pointer("move", g[0] + 158 + 70, g[1] + 100, "wait", 80, "click", "right")
    time.sleep(0.8)
    c = find("Tags")
    ui.move(g[0] + c["x"] + 60, g[1] + c["y"] + c["height"] / 2, 0.8)
    c = find("Green")
    shot("finder-context-tags")
    ui.check("the submenu is there", c is not None, c)
    ui.click(g[0] + c["x"] + 60, g[1] + c["y"] + c["height"] / 2, 1.5)
    tagged = [n for n in names(box) if b"Green" in (os.getxattr(box / n, "user.xdg.tags") if "user.xdg.tags" in os.listxattr(box / n) else b"")]
    ui.check("and tags one file", len(tagged) == 1, tagged)
    # a smart folder's menu lies over the sidebar's rows
    m = Menu(p.pid)
    m.run("File", "New Smart Folder")
    ui.type_text("file")
    time.sleep(1)
    m.run("File", "New Smart Folder")
    time.sleep(0.6)
    ui.key(ui.RETURN, 1.2)
    chord(35, CTRL, SHIFT, settle=1.2)                 # home, so that opening something else would show
    at = ui.window("shelf-finder") or ui.window("org.shelf.finder")
    folders = lambda: (Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/finder.json").read_text().count("smart:/")
    had = folders()
    c = find("gearshape")
    ui.check("in the sidebar", c is not None, c)
    ui.pointer("move", g[0] + 90, g[1] + c["y"] + 14, "wait", 80, "click", "right")
    time.sleep(0.8)
    shot("finder-smart-menu")
    c = find("Delete Smart Folder")
    ui.check("its menu", c is not None, c)
    if c:
        ui.click(g[0] + c["x"] + 40, g[1] + c["y"] + c["height"] / 2, 1.2)
    ui.check("deleted, and nothing else opened", folders() < had and ui.window("home", 1) is not None, at)
    stop(p)
    del os.environ["QT_QPA_GENERIC_PLUGINS"]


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
for part in (finder, preview, textedit, spotlight, activity, calculator, modes, convert, arrange, through, menus):
    if parts and part.__name__ not in parts:
        continue
    try:
        part()
    except Exception as e:  # noqa: BLE001: the next part still tells something
        ui.check(part.__name__, False, repr(e))
        shot(f"broken-{part.__name__}")
        ui.quit_apps("shelf-finder", "shelf-preview", "shelf-textedit", "shelf-calculator")
for name, path in logs.items():
    bad = sorted({line for line in open(path, encoding="utf-8", errors="replace") if any(w in line for w in ("TypeError", "ReferenceError", "Unable to assign", "is not a type", "Cannot assign", "Binding loop"))})
    ui.check(f"{name}: no QML errors", not bad, "".join(bad)[:900])
ui.finish()
