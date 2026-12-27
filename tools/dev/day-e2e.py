#!/usr/bin/env python3
"""A long working day with Shelf's own apps, by pointer and keyboard in the nested session: unpack a download, rename and sort files,
edit a text and print it to a PDF, sign a PDF, take a screenshot and draw on it, find it all in Spotlight, Quick Look it, move it
about with Undo and Redo, two Spaces and two displays. Says how long each thing took. Run it like two-screens.py:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
  SHELL_WRAP="env PATH=$PWD/build/bin:$PATH SHELF_SESSION=1 QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1" SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=900 \
  SHOT_APP_EXITS=1 SHOT_APP_CMD='python3 tools/dev/day-e2e.py dark [part...]' tools/dev/kwin-shot.sh build OUT dark-run-day
(without that PATH the shell starts the installed apps, not these)
Controls are found by their names for a screen reader (a11y.py). Needs qpdf, pdftoppm, pdftotext and Baloo."""
import math
import os
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402
from PIL import Image, ImageChops, ImageDraw  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
want = sys.argv[2:]
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
CTRL, ALT, SHIFT, META, SPACE, LEFT, RIGHT, UP, DOWN = 29, 56, 42, 125, 57, 105, 106, 103, 108
Z, S, P, O, N, C, V, T, Y, A, F, W, THREE = 44, 31, 25, 24, 49, 46, 47, 20, 21, 30, 33, 17, 4
FINDER, TEXT, PREVIEW = "org.shelf.finder", "org.shelf.textedit", "org.shelf.preview"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PLASMA_INTEGRATION_USE_PORTAL="1",
                  QT_LINUX_ACCESSIBILITY_ALWAYS_ON="1", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
down, docs = home / "Downloads", home / "Documents"
desk = Path(os.environ["XDG_CONFIG_HOME"]).parent / "desktop"
for d in (down, docs):
    d.mkdir(parents=True, exist_ok=True)
helpers, times = [], []


def chord(k, *mods, settle=0.6):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "key", k, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(settle)


def shot(name):
    ui.capture(f"day-{name}-{mode}")


def until(what, test, limit=10.0, slow=None):
    """Waits for test(), notes how long it took; slow: more than this many seconds is a complaint."""
    t = time.time()
    while time.time() < t + limit:
        r = test()
        if r:
            took = time.time() - t
            times.append((what, took))
            ui.check(what, slow is None or took <= slow, f"{took:.1f} s")
            return r
        time.sleep(0.1)
    ui.check(what, False, f"not in {limit:.0f} s; in front: {ui.active_window()}")
    shot("failed-" + "".join(c if c.isalnum() else "-" for c in what)[:40])
    return None


def names(d):
    return sorted(p.name for p in d.iterdir()) if d.exists() else []


def press(app, window, name, role=None, settle=0.6, button="click", wait=5):
    b, g = a11y.find(app, name, role, wait), ui.window(window, 3)
    if not b or not g:
        ui.check(f"{name!r} is there in {app}", False, (b, g))
        return None
    x, y = g[0] + b[0] + b[2] / 2, g[1] + b[1] + b[3] / 2
    if button == "click":
        ui.click(x, y, settle)
    return x, y


def spot(name):
    """Where a file's icon is in Finder's front window."""
    b, g = a11y.find("shelf-finder", name, None, 4) or a11y.find("shelf-finder", name + "*", None, 1), ui.window(FINDER, 3)
    return (g[0] + b[0] + b[2] / 2, g[1] + b[1] + min(b[3] / 2, 40)) if b and g else None


def drag(a, b, *mods, steps=25):
    ui.pointer("move", a[0] - 2, a[1] - 2, "wait", 60, "move", *a, "wait", 120, *[x for m in mods for x in ("keydown", m)], "down", "wait", 160,
               *[v for i in range(1, steps + 1) for v in ("move", a[0] + (b[0] - a[0]) * i / steps, a[1] + (b[1] - a[1]) * i / steps, "wait", 14)],
               "wait", 350, "up", *[x for m in mods for x in ("keyup", m)])
    time.sleep(0.4)


def service(*cmd):
    log = open(f"{ui.OUT}/day-{os.path.basename(cmd[0])}.log", "w")
    p = subprocess.Popen(list(cmd), stdout=log, stderr=log, start_new_session=True)
    helpers.append(p)
    return p


def owned(name, limit=12):
    end = time.time() + limit
    while time.time() < end:
        r = subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.DBus", "--object-path", "/org/freedesktop/DBus", "--method",
                            "org.freedesktop.DBus.NameHasOwner", name], capture_output=True, text=True).stdout
        if "true" in r:
            return True
        time.sleep(0.2)
    return False


def session():
    """What a login starts: the portal (our Save panel), Quick Look, the file index. All with this run's own folders."""
    apps = Path(os.environ["XDG_DATA_DIRS"].split(":")[0]) / "applications"
    apps.mkdir(parents=True, exist_ok=True)
    (apps / "org.shelf.portal.desktop").write_text("\n".join(f"Exec={ui.BUILD}/bin/xdg-desktop-portal-shelf" if line.startswith("Exec=") else line
                                                             for line in open(f"{ui.BUILD}/portal/org.shelf.portal.desktop").read().split("\n")))
    subprocess.run(["dbus-update-activation-environment", *[f"{k}={os.environ[k]}" for k in ("HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_DIRS",
                    "XDG_CONFIG_DIRS", "QT_QPA_PLATFORMTHEME", "XDG_CURRENT_DESKTOP", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM", "PATH")]], capture_output=True)
    service("/usr/lib/xdg-permission-store", "--replace")
    service("xdg-desktop-portal-shelf", "--replace")
    owned("org.freedesktop.impl.portal.desktop.shelf")
    service("/usr/lib/xdg-desktop-portal", "--replace")
    ui.check("portal is up", owned("org.freedesktop.portal.Desktop"))
    service("shelf-quicklook", "--service")
    # the harness's desktop is beside its home, not in it
    (Path(os.environ["XDG_CONFIG_HOME"]) / "baloofilerc").write_text(f"[General]\nfolders[$e]={home}/,{desk}/\n")
    service("/usr/lib/kf6/baloo_file")


# ---------------------------------------------------------------- the material
def pdf(path, lines):
    text = b"BT /F 26 Tf 60 700 Td (%s) Tj /F 13 Tf " % lines[0] + b" ".join(b"0 -40 Td (%s) Tj" % s for s in lines[1:]) + b" ET 60 200 m 360 200 l S"
    objs = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Count 1/Kids[3 0 R]>>",
            b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Resources<</Font<</F 4 0 R>>>>/Contents 5 0 R>>",
            b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>", b"<</Length %d>>stream\n%s\nendstream" % (len(text), text)]
    out, table = b"%PDF-1.7\n", b""
    for i, o in enumerate(objs, 1):
        table += b"%010d 00000 n \n" % len(out)
        out += b"%d 0 obj\n%s\nendobj\n" % (i, o)
    path.write_bytes(out + b"xref\n0 6\n0000000000 65535 f \n" + table + b"trailer\n<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % len(out))


def material():
    tmp = home / "tmp-pack"
    tmp.mkdir()
    for i, c in enumerate(("#c84b31", "#346751", "#2d4263"), 1):
        im = Image.new("RGB", (900, 600), c)
        ImageDraw.Draw(im).ellipse((250, 100, 650, 500), fill="#ecdbba")
        im.save(tmp / f"IMG_{i}.png")
    (tmp / "Race Plan.txt").write_text("Race Plan\n\nThe first mile goes out easy.\nThen settle in and count places.\n")
    pdf(tmp / "Permission Slip.pdf", [b"Permission Slip", b"I will be at the meet on Saturday."])
    with zipfile.ZipFile(down / "Meet Pack.zip", "w") as z:
        for f in sorted(tmp.iterdir()):
            z.write(f, "Meet Pack/" + f.name)
            f.unlink()
    tmp.rmdir()


pack = down / "Meet Pack"
finder = None


# ---------------------------------------------------------------- the day
def unpack():
    """Finder on Downloads; the zip opened with the keyboard; into the folder it made."""
    global finder
    log = open(f"{ui.OUT}/day-finder.log", "w")
    finder = subprocess.Popen(["shelf-finder", str(down)], stdout=log, stderr=log)
    until("Finder opens", lambda: ui.window(FINDER, 0), 15, 2.5)
    time.sleep(1.2)
    ui.type_text("meet")
    time.sleep(1.0)
    chord(O, CTRL, settle=0)
    until("the download is unpacked", lambda: len(names(pack)) == 5, 15, 3)
    ui.check("the zip is still there", (down / "Meet Pack.zip").exists())
    time.sleep(1.2)
    shot("1-unpacked")
    chord(O, CTRL, settle=1.2)      # what was unpacked is selected: Cmd+O goes in
    ui.check("the new folder was selected: Cmd+O opens it", "Meet Pack" in ui.active_window(), ui.active_window())
    if "Meet Pack" not in ui.active_window():
        ui.key(ui.ESC)
        a = spot("Meet Pack")
        if a:
            ui.pointer("move", *a, "wait", 60, "click", "wait", 90, "click")
            time.sleep(1.2)


def rename_and_sort():
    """A rename by Return, a new folder, three pictures dragged into it; all of it undone and redone."""
    ui.type_text("race")
    time.sleep(1.0)
    ui.key(ui.RETURN, 0.8)
    shot("2-rename")
    chord(A, CTRL, settle=0.2)
    ui.type_text("Saturday Plan.txt")
    ui.key(ui.RETURN, 0)
    until("renamed", lambda: "Saturday Plan.txt" in names(pack), 5, 1)
    time.sleep(0.8)
    chord(N, CTRL, SHIFT, settle=1.2)
    chord(A, CTRL, settle=0.2)
    ui.type_text("Photos")
    ui.key(ui.RETURN, 0)
    until("a new folder with a name", lambda: (pack / "Photos").is_dir(), 5, 1)
    time.sleep(1.2)
    first = spot("IMG_1.png")
    if not first:
        ui.check("the pictures are found by name", False, [t[2] for t in a11y.controls("shelf-finder")][:40])
        return
    ui.click(*first)
    for n in ("IMG_2.png", "IMG_3.png"):
        at = spot(n)
        ui.pointer("keydown", CTRL, "move", *at, "wait", 80, "click", "keyup", CTRL)
        time.sleep(0.3)
    shot("2-selected")
    drag(first, spot("Photos"))
    until("three pictures dragged into the folder", lambda: len(names(pack / "Photos")) == 3, 6, 2)
    time.sleep(1.0)
    shot("2-sorted")
    chord(Z, CTRL, settle=0)
    until("Undo brings them back", lambda: names(pack / "Photos") == [] and "IMG_3.png" in names(pack), 6, 1.5)
    time.sleep(0.6)
    chord(Z, CTRL, SHIFT, settle=0)
    until("Redo sorts them again", lambda: len(names(pack / "Photos")) == 3, 6, 1.5)
    time.sleep(0.6)


def write_and_print():
    """The text opened from Finder, a line added, saved, printed to a PDF next to it."""
    ui.click(*(spot("Saturday Plan.txt") or (700, 400)))
    chord(O, CTRL, settle=0)
    g = until("the text opens from Finder", lambda: ui.window("Saturday Plan", 0) if "extedit" in ui.active_window() else None, 12, 2)
    if not g:
        return
    time.sleep(0.8)
    chord(107, CTRL, settle=0.2)      # Ctrl+End, what keyd makes of Cmd+Down
    ui.type_text("bring spikes and water.")   # TextEdit makes the first letter a capital
    ui.key(ui.RETURN)
    chord(S, CTRL, settle=0)
    until("saved", lambda: "Bring spikes and water" in (pack / "Saturday Plan.txt").read_text(), 5, 1)
    ui.check("only the line was added", (pack / "Saturday Plan.txt").read_text() == "Race Plan\n\nThe first mile goes out easy.\nThen settle in and count places.\nBring spikes and water.\n",
             repr((pack / "Saturday Plan.txt").read_text()))
    shot("3-written")
    chord(P, CTRL, settle=0)
    until("the print sheet", lambda: a11y.find("shelf-textedit", "PDF*", None, 0), 8, 2)
    time.sleep(0.8)
    shot("3-print")
    if not press("shelf-textedit", "Print", "PDF*", settle=0.8):
        return
    shot("3-pdf-menu")
    for _ in range(2):
        ui.key(DOWN, 0.15)
    ui.key(ui.RETURN, 0)
    until("the Save panel", lambda: "Save" in ui.active_window() or "portal" in ui.active_window().lower(), 8, 2)
    time.sleep(1.0)
    shot("3-save-panel")
    ui.key(ui.RETURN, 0)
    made = until("the PDF is there", lambda: next((p for d in (pack, docs, home, desk) for p in d.glob("*.pdf") if p.name != "Permission Slip.pdf"), None), 8, 2)
    if made:
        t = subprocess.run(["pdftotext", str(made), "-"], capture_output=True, text=True).stdout
        ui.check("with the text", "Bring spikes and water" in t, (made.name, t[:80]))
        ui.check("beside the text, with its name", made == pack / "Saturday Plan.pdf", made)
    time.sleep(0.8)
    ui.check("the print sheet has gone with it", a11y.find("shelf-textedit", "PDF*", None, 0) is None)
    chord(ui.CODES["q"], META, settle=1.0)
    ui.check("Cmd+Q quits TextEdit without a question", ui.window(TEXT, 0) is None, ui.active_window())


def page(f):
    subprocess.run(["pdftoppm", "-r", "72", "-png", "-singlefile", str(f), str(home / "page")], check=True)
    return Image.open(home / "page.png").convert("RGB").copy()


def sign():
    """The PDF from Finder into Preview: Markup, a signature drawn, put on the line, saved."""
    slip = pack / "Permission Slip.pdf"
    empty = page(slip)
    ui.check("Finder is in front again", "inder" in ui.active_window(), ui.active_window())
    ui.click(*(spot("Permission Slip.pdf") or (700, 400)))
    chord(O, CTRL, settle=0)
    if not until("the PDF opens from Finder", lambda: ui.window("Permission Slip", 0) if "review" in ui.active_window() else None, 12, 2):
        return
    time.sleep(1.2)
    press("shelf-preview", PREVIEW, "Show Markup Toolbar", settle=0.8)
    press("shelf-preview", PREVIEW, "Sign", settle=0.8)
    shot("4-sign-menu")
    ui.key(DOWN, 0.2)
    ui.key(ui.RETURN, 0)
    d = until("the sheet to draw on", lambda: ui.window("Create Signature", 0), 5, 1.5)
    if d:
        cx, cy = d[0] + 60, d[1] + 130
        ui.pointer("move", cx, cy, "wait", 80, "down", *[v for i in range(90) for v in ("move", cx + i * 3.6, cy + 34 * math.sin(i / 5) * (1 - i / 140), "wait", 8)], "up")
        time.sleep(0.4)
        shot("4-drawn")
        ui.key(ui.RETURN, 1.2)
    chord(S, CTRL, settle=0)
    box = until("the signature is in the file", lambda: ImageChops.difference(empty, page(slip)).convert("L").point(lambda v: 255 if v > 40 else 0).getbbox(), 8, 2.5)
    shot("4-signed")
    ui.check("the page's own text is still text", "meet on Saturday" in subprocess.run(["pdftotext", str(slip), "-"], capture_output=True, text=True).stdout, box)
    chord(ui.CODES["q"], META, settle=1.2)
    ui.check("Cmd+Q quits Preview without a question", ui.window(PREVIEW, 0) is None, ui.active_window())


def indexed(f):
    """The file index has it: what Spotlight asks (and the only way a saved file can get lost there unseen)."""
    return str(f) in subprocess.run(["baloosearch6", "-l", "50", f.stem], capture_output=True, text=True).stdout


def screenshot():
    """Cmd+Shift+3, the thumbnail clicked, a stroke drawn on it, done."""
    before = set(names(desk))
    chord(THREE, META, SHIFT, settle=0)
    # one for each display, "... (2).png" the second one's: the thumbnail is the first one's
    new = until("a screenshot on the desktop", lambda: sorted(n for n in set(names(desk)) - before if n.endswith(".png") and "(2)" not in n), 8, 2)
    if not new:
        return
    time.sleep(0.9)
    shot("5-thumbnail")
    f = desk / new[0]
    was = f.read_bytes()
    size = Image.open(f).size
    print("     screenshots:", new, size)
    # the thumbnail floats at the lower right of the display the pointer is on
    ui.click(1440 - 110, 900 - 160, 0)
    if not until("the thumbnail opens Markup", lambda: "review" in ui.active_window(), 8, 2):
        return
    until("the index has the screenshot", lambda: indexed(f), 20)
    time.sleep(1.5)
    press("shelf-preview", PREVIEW, "Sketch", settle=0.5)
    g = ui.window(PREVIEW)
    x, y = g[0] + g[2] * 0.55, g[1] + g[3] * 0.5
    ui.pointer("move", x, y, "wait", 80, "down", *[v for i in range(40) for v in ("move", x + i * 4, y + 30 * math.sin(i / 4), "wait", 8)], "up")
    time.sleep(0.6)
    shot("5-drawn")
    chord(S, CTRL, settle=0)
    until("the drawing is saved", lambda: f.read_bytes() != was, 6, 2)
    until("the index still has it", lambda: indexed(f), 30)
    ui.check("same size, a whole picture", Image.open(f).size == size and Image.open(f).convert("RGB").getpixel((5, 5)) is not None)
    chord(ui.CODES["q"], META, settle=1.2)
    ui.check("Preview is gone", ui.window(PREVIEW, 0) is None, ui.active_window())
    shutil.copy(f, docs)     # the harness's desktop isn't in its home, and Spotlight shows what is


def spotlight():
    """Each thing made today by its name, and the text by what is in it; Quick Look from there."""
    def results(q):
        ui.shell("ShowSpotlight", "")
        time.sleep(0.9)
        ui.type_text(q)

    def rows():
        return [t[2] for t in a11y.controls("shelf-shell") if t[4][2] > 300]
    print("     index:", subprocess.run(["balooctl6", "status"], capture_output=True, text=True).stdout.replace("\n", " | ")[:200])
    for q, want_ in (("saturday plan", "Saturday Plan"), ("permission", "Permission Slip"), ("img 2", "IMG_2"), ("screenshot", "Screenshot 20"), ("spikes", "Saturday Plan")):
        results(q)
        if q == "screenshot":   # the app and its actions come first and fill the panel on this display: down to the file
            time.sleep(1.5)
            for _ in range(4):
                ui.key(DOWN, 0.15)
        until(f"Spotlight finds {want_!r} for {q!r}", lambda: any(want_ in r for r in rows()), 25 if q != "spikes" else 45, 4 if q != "spikes" else 45)
        if q == "permission":
            shot("6-spotlight")
            chord(Y, CTRL, settle=1.5)
            shot("6-spotlight-preview")
        print("     rows:", rows()[:6])
        ui.shell("CloseAll")
        time.sleep(0.7)


def look(prop):
    return subprocess.run(["busctl", "--user", f"--address={os.environ['DBUS_SESSION_BUS_ADDRESS']}", "get-property", "org.shelf.QuickLook1", "/QuickLook",
                           "org.shelf.QuickLook1", prop], capture_output=True, text=True).stdout.strip().split(" ", 1)[-1].strip('"')


def quicklook():
    """Space in Finder, the arrows to the next file, Space again."""
    g = ui.window(FINDER)
    ui.click(g[0] + g[2] // 2, g[1] + 24)
    ui.click(*(spot("Permission Slip.pdf") or (700, 400)))
    ui.key(SPACE, 0)
    until("Space shows Quick Look", lambda: look("Visible") == "true", 5, 1)
    time.sleep(1.0)
    shot("7-quicklook")
    one = look("CurrentUri")
    ui.key(RIGHT, 0)
    until("the arrow goes to the next file", lambda: look("CurrentUri") != one, 4, 1)
    time.sleep(0.8)
    shot("7-quicklook-next")
    ui.key(SPACE, 0)
    until("Space closes it", lambda: look("Visible") == "false", 4, 1)
    time.sleep(0.6)


def move_about():
    """Copy and move by the keyboard between folders, the Trash, five times Undo and five times Redo: nothing is lost."""
    def tree():
        return {str(p.relative_to(home)): p.read_bytes() if p.is_file() else b"/" for d in (down, docs) for p in d.rglob("*")}
    start = tree()
    states = [start]

    def did(what, test):
        until(what, test, 6, 1.5)
        time.sleep(0.9)
        states.append(tree())
        ui.check("  (and that changed something)", states[-1] != states[-2])
    ui.click(*(spot("Saturday Plan.txt") or (700, 400)))
    chord(C, CTRL)
    chord(O, CTRL, SHIFT, settle=1.2)
    chord(V, CTRL, settle=0)
    did("copied into Documents", lambda: (docs / "Saturday Plan.txt").exists())
    chord(N, CTRL, SHIFT, settle=0)
    did("a folder in Documents", lambda: (docs / "untitled folder").is_dir())
    chord(A, CTRL, settle=0.2)
    ui.type_text("Meets")
    ui.key(ui.RETURN, 0)
    did("named", lambda: (docs / "Meets").is_dir())
    ui.click(*(spot("Saturday Plan.txt") or (700, 400)))
    chord(C, CTRL)
    ui.click(*(spot("Meets") or (700, 400)))
    chord(O, CTRL, settle=1.2)
    chord(V, CTRL, ALT, settle=0)
    did("moved with Cmd+Option+V", lambda: (docs / "Meets/Saturday Plan.txt").exists() and not (docs / "Saturday Plan.txt").exists())
    ui.type_text("satur")
    time.sleep(1)
    chord(14, CTRL, settle=0)
    did("to the Trash", lambda: not (docs / "Meets/Saturday Plan.txt").exists())
    shot("8-moved")
    for i in (4, 3, 2, 1, 0):
        chord(Z, CTRL, settle=0)
        until(f"Undo {5 - i}", lambda: tree() == states[i], 5, 1.5)
        time.sleep(0.5)
    shot("8-all-undone")
    ui.check("back at the start, not a byte lost", tree() == start, sorted(set(tree()) ^ set(start)))
    ui.check("the window left the folder that went", "Documents" in ui.active_window(), ui.active_window())
    for i in (1, 2, 3, 4, 5):
        chord(Z, CTRL, SHIFT, settle=0)
        until(f"Redo {i}", lambda: tree() == states[i], 5, 1.5)
        time.sleep(0.5)
    chord(Z, CTRL, settle=1.2)
    shot("8-undone")


def spaces():
    """A second Space: the text's window goes there with the keys, and comes back; the Dock finds it."""
    ui.kwin_js("if (workspace.desktops.length < 2) workspace.createDesktop(1, 'Desktop 2')")
    app = subprocess.Popen(["shelf-textedit", str(pack / "Saturday Plan.txt")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ui.window(TEXT, 10)
    time.sleep(1)
    here = lambda: ui.kwin_js("print(workspace.desktops.indexOf(workspace.currentDesktop))").splitlines()[-1]  # noqa: E731
    ui.check("on the first Space", here() == "0", here())
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('textedit')) w.desktops = [workspace.desktops[1]]")
    time.sleep(0.8)
    chord(RIGHT, CTRL, settle=0)
    until("Ctrl+Right goes to the second Space", lambda: here() == "1", 3, 1)
    time.sleep(1)
    shot("9-space-2")
    ui.type_text("x")
    ui.check("its window has the keyboard there", "extedit" in ui.active_window(), ui.active_window())
    chord(Z, CTRL)
    chord(LEFT, CTRL, settle=0)
    until("Ctrl+Left comes back", lambda: here() == "0", 3, 1)
    time.sleep(1)
    ui.check("Finder has the keyboard here", "inder" in ui.active_window(), ui.active_window())
    chord(UP, CTRL, settle=1.4)
    shot("9-mission-control")
    ui.key(ui.ESC, 1.2)
    ui.pointer("keydown", CTRL, "key", 61, "keyup", CTRL)   # Ctrl+F3, T, Return: TextEdit's tile
    time.sleep(0.6)
    ui.type_text("te")
    ui.type_text("x")
    shot("9-dock-keys")
    ui.key(ui.RETURN, 0)
    until("its Dock tile goes to the Space with the window", lambda: here() == "1", 4, 1.5)
    time.sleep(0.8)
    chord(LEFT, CTRL, settle=1.2)
    app.terminate()


def displays():
    """Finder's window dragged by its title bar to the second display: menus, Quick Look and Spotlight go along."""
    outs = ui.kwin_js("print(JSON.stringify(workspace.screens.map(s => [s.geometry.x, s.geometry.y, s.geometry.width, s.geometry.height])))")
    print("     displays:", outs.splitlines()[-1])
    g = ui.window(FINDER)
    bar = (g[0] + g[2] * 0.42, g[1] + 24)
    drag(bar, (bar[0] + 1440, bar[1] + 40), steps=50)
    time.sleep(1)
    n = ui.window(FINDER)
    ui.check("the window follows the pointer to the second display", abs(n[0] - g[0] - 1440) < 60, (g, n))
    ui.check("and keeps its size", n[2:] == g[2:], (g, n))
    at = spot("Meets")
    ui.check("a file to look at", at is not None)
    if at:
        ui.click(*at)
        ui.key(SPACE, 1.4)
        q = ui.window("org.shelf.quicklook", 2)
        ui.check("Quick Look opens on that display", q is not None and q[0] >= 1440, q)
        shot("10-displays")
        ui.key(SPACE, 0.8)
    ui.shell("ShowSpotlight", "")
    time.sleep(1.2)
    shot("10-spotlight")
    ui.shell("CloseAll")
    time.sleep(0.6)


DAY = [unpack, rename_and_sort, write_and_print, sign, screenshot, spotlight, quicklook, move_about, spaces, displays]
ui.hold_pointer()
time.sleep(2)
material()
session()
for part in DAY:
    if want and part.__name__ not in want and part is not unpack:
        continue
    print("--", part.__name__, flush=True)
    try:
        part()
    except Exception as e:  # noqa: BLE001: the rest of the day still tells something
        ui.check(part.__name__ + " ran to its end", False, repr(e))
        shot("failed-" + part.__name__)
print("TIMES", ", ".join(f"{w} {t:.1f}" for w, t in sorted(times, key=lambda x: -x[1])[:12]))
bad = [x for f in Path(ui.OUT).glob("day-*.log") for x in f.read_text(errors="replace").splitlines()
       if any(k in x for k in ("TypeError", "ReferenceError", "Unable to assign", "Binding loop", "is not a type", "ASSERT", "Segmentation"))]
ui.check("no errors in the logs", not bad, bad[:5])
ui.quit_apps("shelf-finder", "shelf-textedit", "shelf-preview", "shelf-screenshot", "baloo_file", "baloo_file_extractor")
for p in helpers:
    if p.poll() is None:
        p.terminate()
ui.finish()
