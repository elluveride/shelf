#!/usr/bin/env python3
"""Settings > Appearance > Customize Icons…, Icon set, and the Clear and Tinted styles, clicked for real with a Finder window and the
Dock in sight: they have to change at once, a dropped, a chosen and a set's picture, damaged ones have to be refused in words, and
going back has to give the same picture as before.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHELL_WRAP="python3 $PWD/tools/dev/icons-e2e.py seed bash tools/dev/with-uitree.sh" SHOT_APP_EXITS=1 SHOT_APP_WAIT=400 \\
  SHOT_APP_CMD="python3 tools/dev/icons-e2e.py light" tools/dev/kwin-shot.sh build <out> light-run-icons"""
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
CONFIG, HOME, DATA = Path(os.environ["XDG_CONFIG_HOME"]), Path(os.environ["HOME"]), Path(os.environ["XDG_DATA_HOME"])
assert all(".cache" in str(p) for p in (CONFIG, HOME, DATA)), "only in the harness's throwaway home"

from PIL import Image, ImageChops, ImageDraw  # noqa: E402

if MODE == "seed":   # an icon set that has some of the icons, before the shell starts
    for name, color in (("apps/system-file-manager", "#d02020"), ("apps/utilities-terminal", "#d02020"), ("apps/web-browser", "#d08020"), ("places/folder", "#20a040")):
        f = DATA / f"icons/Rounds/256/{name}.png"
        f.parent.mkdir(parents=True, exist_ok=True)
        im = Image.new("RGBA", (256, 256))
        ImageDraw.Draw(im).ellipse((8, 8, 248, 248), fill=color)
        ImageDraw.Draw(im).rectangle((88, 108, 168, 148), fill="white")
        im.save(f)
    (DATA / "icons/Rounds/index.theme").write_text("[Icon Theme]\nName=Rounds\nDirectories=256/apps,256/places\n")
    os.execvp(sys.argv[2], sys.argv[2:])

sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

PREFIX = next(d for d in os.environ["XDG_DATA_DIRS"].split(":") if d.endswith("/prefix/share"))[:-6]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PLASMA_INTEGRATION_USE_PORTAL="1", QT_FORCE_STDERR_LOGGING="1", PATH=f"{PREFIX}/bin:" + os.environ["PATH"])
SETTINGS, FINDER = "org.shelf.settings", "org.shelf.finder"
OWN = DATA / "shelf/icons"


def start(*cmd):
    return subprocess.Popen(list(map(str, cmd)), stdout=open(f"{ui.OUT}/icons-{Path(cmd[0]).name}-{MODE}.log", "w"), stderr=subprocess.STDOUT, start_new_session=True)


def place(match, x, y, w, h):
    ui.check(f"{match} has a window", ui.window(match, 20) is not None)
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('%s')) w.frameGeometry = {x: %d, y: %d, width: %d, height: %d};" % (match, x, y, w, h))


def find(name, wait=5.0, role=None, last=False):
    """the box of a control in Settings once it has come to rest"""
    end, was = time.time() + wait, None
    while time.time() < end:
        a = a11y.app("ettings", 1)
        boxes = [b for _, r, n, _, b in a11y.walk(a) if (n == name or n.startswith(name + ",")) and b[2] > 0 and (role is None or role in r)] if a else []
        if boxes:
            b = boxes[-1 if last else 0]
            if b == was:
                return b
            was = b
        time.sleep(0.2)
    return None


def press(name, settle=0.7, right=False, **kw):
    b, g = find(name, **kw), ui.window(SETTINGS, 2)
    ui.check(f"there is {name!r}", b is not None)
    if b:
        ui.click(g[0] + b[0] + (b[2] - 24 if right else b[2] / 2), g[1] + b[1] + b[3] / 2, settle)


def conf():
    f = CONFIG / "shelf/shell.conf"
    return f.read_text() if f.exists() else ""


def dock_icon(index):
    """box of the nth tile of the Dock (Finder is 0): the harness's Dock is always the same"""
    return (394 + 58 * index, 835, 440 + 58 * index, 881)


def pixel(box, im=None):
    im = im or Image.open(ui.capture("icons-now")).convert("RGB")
    r = im.crop(box).resize((1, 1), Image.Resampling.BOX).getpixel((0, 0))
    return r


def soon(what, test, limit=3.0):
    """it changes, and how long that took (a capture takes a good part of it)"""
    ui.move(1436, 500, 0.05)
    t = time.time()
    ok = ui.wait_for(lambda: test(pixel(dock_icon(0))), limit)
    ui.check(what, ok, f"{time.time() - t:.1f} s, {pixel(dock_icon(0))}")


red = lambda p: p[0] > p[2] + 60  # noqa: E731
green = lambda p: p[1] > p[0] + 60 and p[1] > p[2] + 40  # noqa: E731
blue = lambda p: p[2] > p[0] + 40  # noqa: E731
grey = lambda p: max(p) - min(p) < 26  # noqa: E731


def screen(name):
    ui.move(1436, 500, 1.4)
    return Image.open(ui.capture(f"icons-{name}-{MODE}")).convert("RGB")


def to_the_icons():
    g = ui.window(SETTINGS, 5)
    ui.move(g[0] + 450, g[1] + 400)
    for _ in range(12):   # to the icons
        b = find("Customize Icons\u2026", 1)
        if b and b[1] + b[3] < g[3] - 30:
            break
        ui.pointer("wheel", 15, 2)
        time.sleep(0.3)


pictures = HOME / "Pictures"
pictures.mkdir(exist_ok=True)
Image.new("RGB", (700, 700), "#18b048").save(pictures / "a-green.png")
(pictures / "b-linked.svg").write_text('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 9 9"><image width="9" height="9" href="/etc/hostname"/></svg>')
(pictures / "c-broken.png").write_bytes((pictures / "a-green.png").read_bytes()[:300])

ui.hold_pointer()
finder = start("shelf-finder", pictures)
place(FINDER, 10, 40, 640, 420)
settings = start("shelf-settings", "--pane", "appearance")
place(SETTINGS, 690, 40, 740, 760)
time.sleep(2.5)
to_the_icons()
time.sleep(1)
before = screen("before")

# ---- one app
press("Customize Icons\u2026", 1.2)
ui.type_text("finder")
time.sleep(0.6)
press("Finder", role="list item")
ui.capture(f"icons-sheet-{MODE}")


def drop(name):
    """a file dragged out of the Finder window onto the preview"""
    b = a11y.find("shelf-finder", name, None, 4) or a11y.find("shelf-finder", name + "*", None, 2)
    f, s, to = ui.window(FINDER, 2), ui.window(SETTINGS, 2), find("Icon of Finder")
    if not (b and f and s and to):
        ui.check(f"{name} can be dragged", False, (b, to))
        return
    a, z = (f[0] + b[0] + b[2] / 2, f[1] + b[1] + min(b[3] / 2, 40)), (s[0] + to[0] + to[2] / 2, s[1] + to[1] + to[3] / 2)
    ui.pointer("move", a[0] - 2, a[1] - 2, "wait", 60, "move", *a, "wait", 120, "down", "wait", 160,
               *[v for i in range(1, 26) for v in ("move", a[0] + (z[0] - a[0]) * i / 25, a[1] + (z[1] - a[1]) * i / 25, "wait", 14)], "wait", 400)
    ui.capture(f"icons-dragging-{MODE}")
    ui.pointer("up")


drop("a-green.png")
soon("a dropped picture is in the Dock at once", green)
files = lambda: sorted(p.name for p in OWN.glob("*"))  # noqa: E731
ui.check("it is kept as a fitted PNG", files() == ["finder.fit.png"], files())
time.sleep(1)
ui.capture(f"icons-own-{MODE}")
press("Use as is", role="check box")
ui.check("as it is", ui.wait_for(lambda: files() == ["finder.png"], 3), files())
for bad, says in (("b-linked.svg", "other files"), ("c-broken.png", "damaged")):
    drop(bad)
    said = lambda: [n for _, _, n, _, _ in a11y.walk(a11y.app("ettings", 1)) if says in n]  # noqa: E731
    ui.check(f"{bad} is refused in words", ui.wait_for(said, 8), said())
ui.capture(f"icons-refused-{MODE}")
ui.check("and the icon stays", files() == ["finder.png"] and green(pixel(dock_icon(0))))
press("Use Original")
soon("the original again", lambda p: blue(p) and not green(p))
ui.check("nothing is left behind", files() == [], files())

press("Choose from Icon Set\u2026", 1.2)
ui.capture(f"icons-set-list-{MODE}")
b = find("Show icons of", 3)
if b:                                    # the pop-up: the set of this test
    s = ui.window(SETTINGS, 2)
    ui.click(s[0] + b[0] + b[2] - 12, s[1] + b[1] + b[3] / 2, 0.8)
    ui.type_text("rounds")
    ui.key(ui.RETURN, 1.2)
press("utilities-terminal", role="list item")
ui.capture(f"icons-set-chosen-{MODE}")
press("Choose", 0.1)
soon("an icon of a set", red)
press("Use Original")
soon("and back", blue)
ui.key(1)                                # Esc
ui.check("Escape closes the sheet", ui.wait_for(lambda: find("Search:", 0.6, last=True) is None or find("Icon of Finder", 0.6) is None, 4))
time.sleep(0.6)


# ---- the whole set
def popup(row, letters):
    press(row, 0.9, right=True)
    ui.type_text(letters)
    ui.key(ui.RETURN, 0.05)


popup("Icon set", "rounds")
soon("the set is in the Dock at once", red)
im = screen("set")
ui.check("what it lacks is Shelf's", ImageChops.difference(im.crop(dock_icon(7)), before.crop(dock_icon(7))).convert("L").point(lambda v: 255 if v > 5 else 0).getbbox() is None)
ui.check("saved", "iconSet=Rounds" in conf(), conf())
ui.shell("ShowSpotlight", "terminal")
time.sleep(1.5)
ui.capture(f"icons-set-spotlight-{MODE}")
ui.shell("CloseAll")
ui.shell("ToggleApps")
time.sleep(2)
ui.capture(f"icons-set-apps-{MODE}")
ui.shell("CloseAll")
time.sleep(1)
popup("Icon set", "shelf")
soon("Shelf's own again", blue)

# ---- the styles
for style, test in (("Clear", grey), ("Tinted", blue)):
    press(f"Icon & widget style, {style}", 0.1)
    soon(f"{style} is in the Dock at once", test)
    for how in ("light", "dark"):
        popup("Icon brightness", how)
        time.sleep(1.2)
        ui.check(f"{style}, {how}: saved", f"iconStyle={style.lower()}-{how}" in conf(), conf())
        screen(f"{style.lower()}-{how}")
press("Icon & widget style, Default", 0.8)
time.sleep(1.5)
ui.check("the settings file is as before", "icon" not in conf().lower() or "iconStyle=default" in conf(), conf())
after = screen("after")
diff = lambda a, b: ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 5 else 0).getbbox()  # noqa: E731
for what, box in (("the Dock", (375, 815, 1065, 900)), ("Finder's pictures", (175, 95, 420, 185))):
    ui.check(f"{what} as before", diff(before.crop(box), after.crop(box)) is None, diff(before.crop(box), after.crop(box)))

# ---- the file panel. Last: with the portal there Qt sends dropped files through its document store, which this session lacks
settings.terminate()
settings.wait()
os.rename(f"{ui.OUT}/icons-shelf-settings-{MODE}.log", f"{ui.OUT}/icons-first-settings-{MODE}.log")
portal = start("bash", HERE / "portal-e2e.sh", ui.BUILD, "none")
VERSION = ["gdbus", "call", "--session", "--dest", "org.freedesktop.portal.Desktop", "--object-path", "/org/freedesktop/portal/desktop",
           "--method", "org.freedesktop.DBus.Properties.Get", "org.freedesktop.portal.FileChooser", "version"]
ui.check("the portal is up", ui.wait_for(lambda: subprocess.run(VERSION, capture_output=True).returncode == 0, 30))
settings = start("shelf-settings", "--pane", "appearance")
place(SETTINGS, 690, 40, 740, 760)
time.sleep(2.5)
to_the_icons()
press("Customize Icons\u2026", 1.2)
ui.type_text("finder")
time.sleep(0.6)
press("Finder", role="list item")
press("Choose Picture\u2026", 0.1)
g = ui.window("Choose a Picture", 10)
ui.check("the file panel opens", g is not None)
time.sleep(1.5)
ui.capture(f"icons-panel-{MODE}")
if g:
    ui.pointer("move", g[0] + 228, g[1] + 120, "wait", 100, "click", "wait", 80, "click")   # into Pictures, then the first file
    time.sleep(1.5)
    ui.click(g[0] + 228, g[1] + 120)
    ui.capture(f"icons-panel-chosen-{MODE}")
    ui.click(g[0] + g[2] - 60, g[1] + g[3] - 32, 0.1)
    soon("a chosen picture", green, 6)
    press("Use Original")
    soon("and back again", blue)
text = "".join(Path(f"{ui.OUT}/icons-{n}-{MODE}.log").read_text(errors="replace") for n in ("first-settings", "shelf-settings", "shelf-finder"))
ui.check("no QML errors", not any(w in text for w in ("TypeError", "ReferenceError", "Unable to assign", "is not a type")), text[-600:])
for p in (finder, settings):
    p.terminate()
os.killpg(portal.pid, 15)
ui.finish()
