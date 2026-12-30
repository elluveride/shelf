#!/usr/bin/env python3
"""Two fingers sideways in Finder, System Settings and the App Store, with KWin's touchpad scrolling (org.shelf.DevInput, no real
touchpad): the page goes with the fingers, comes back when they let go early, turns when they went far enough.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_CMD='python3 tools/dev/swipe-back.py dark' SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-swipe
parts: finder settings appstore"""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import dbus  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
PARTS = sys.argv[2:] or ["finder", "settings", "appstore"]
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
fingers = dbus.Interface(dbus.SessionBus().get_object("org.kde.KWin", "/ShelfDevInput"), "org.shelf.DevInput")
env = os.environ | {"PATH": f"{ui.BUILD}/bin:" + os.environ["PATH"], "QT_QPA_PLATFORMTHEME": "kde", "XDG_CURRENT_DESKTOP": "KDE", "SHELF_APPSTORE_OFFLINE": "1",
                    "DBUS_SYSTEM_BUS_ADDRESS": "unix:path=/nonexistent", "SHELF_APPSTORE_CACHE": str(home / "store")}


def swipe(dx, dy=0, ms=400, wait=True):
    steps = max(8, ms // 8)
    fingers.Scroll(float(dx), float(dy), steps, 8, True)      # +dx: the fingers go to the right
    if wait:
        time.sleep(steps * 0.008 + 1.0)


def title(app):
    return ui.kwin_js("for (const w of workspace.windowList()) if (!w.deleted && w.normalWindow && w.resourceClass.includes('%s')) print(w.caption.split(' \u2014 ')[0])" % app).splitlines()[-1:]


def start(app, *cmd):
    p = subprocess.Popen(cmd, env=env, stdout=open(f"{ui.OUT}/{MODE}-{cmd[0]}.log", "w"), stderr=subprocess.STDOUT)
    ui.check(f"{cmd[0]} opens", ui.window(app, 25) is not None)
    time.sleep(1.5)
    return p


def inside(app, fx, fy):
    x, y, w, h = ui.window(app)
    return x + fx * w, y + fy * h


def shot(name, app):
    """the window's picture"""
    x, y, w, h = map(round, ui.window(app))
    path = ui.capture(f"{MODE}-swipe-{name}")
    im = Image.open(path).convert("RGB").crop((x, y, x + w, y + h))
    im.save(path)
    return im


def off(a, b):
    d = ImageChops.difference(a, b).convert("L")
    return sum(d.point(lambda v: 255 if v > 24 else 0).histogram()[255:])


def halfway(app, name, way):
    """held in the middle: the page has moved by what the fingers have, the rest of the window hasn't"""
    before = shot(name + "-before", app)
    swipe(way * 300, ms=1600, wait=False)
    time.sleep(1.2)
    now = shot(name + "-held", app)
    time.sleep(2)
    return before, now


def finder():
    app = "org.shelf.finder"
    for d in ("Alpha", "Beta"):
        (home / "Documents" / d).mkdir(parents=True, exist_ok=True)
    for i in range(60):
        (home / "Documents" / f"Note {i:02}.txt").write_text("x")
    p = start(app, "shelf-finder", str(home))
    ui.pointer("move", *map(round, inside(app, 0.6, 0.6)))
    where = lambda want: ui.wait_for(lambda: title(app) == [want], 4)  # noqa: E731
    first = title(app)
    ui.pointer("keydown", 29, "keydown", 42, "key", 24, "keyup", 42, "keyup", 29)      # Ctrl+Shift+O: Documents
    ui.check("Finder shows Documents", where("Documents"), title(app))
    swipe(260)
    ui.check("fingers to the right: back", where(first[0]), title(app))
    swipe(-260)
    ui.check("to the left: forward", where("Documents"), title(app))
    swipe(-260)
    ui.check("nothing to go forward to: stays", title(app) == ["Documents"], title(app))
    before, now = halfway(app, "finder", 1)
    ui.check("the page goes with the fingers", off(before, now) > 5000, off(before, now))
    side = (0, 0, 160, before.height)
    ui.check("the sidebar stays", off(before.crop(side), now.crop(side)) < 200, off(before.crop(side), now.crop(side)))
    where(first[0])
    swipe(-260)
    where("Documents")
    before = shot("finder-documents", app)
    swipe(60, ms=900)       # slow and short
    after = shot("finder-let-go", app)
    ui.check("let go early: nothing happened", title(app) == ["Documents"] and off(before, after) < 400, (title(app), off(before, after)))
    swipe(0, -300)
    ui.check("up and down scrolls", title(app) == ["Documents"] and off(before, shot("finder-scrolled", app)) > 3000, title(app))
    x, y = inside(app, 0.6, 0.6)
    ui.pointer("move", round(x), round(y), "wait", 60, "wheel", 15, 5, 30)
    ui.check("a wheel doesn't turn the page", title(app) == ["Documents"])
    ui.pointer("keydown", 29, "key", 4, "keyup", 29)          # Ctrl+3: columns
    time.sleep(1)
    swipe(260)
    shot("finder-columns", app)
    ui.check("columns that fit: back as well", where(first[0]), title(app))
    p.terminate()
    p.wait(5)


def settings():
    app = "org.shelf.settings"
    p = start(app, "shelf-settings", "--pane", "general")
    top = title(app)
    subprocess.run(["shelf-settings", "--pane", "general/about"], env=env, timeout=20)
    ui.check("Settings shows About", ui.wait_for(lambda: title(app) != top, 5), title(app))
    about = title(app)
    ui.pointer("move", *map(round, inside(app, 0.65, 0.6)))
    before, now = halfway(app, "settings", 1)
    ui.check("the page goes with the fingers", off(before, now) > 5000, off(before, now))
    ui.check("back to General", ui.wait_for(lambda: title(app) == top, 4), title(app))
    swipe(-260)
    ui.check("and forward to About", ui.wait_for(lambda: title(app) == about, 4), title(app))
    before = shot("settings-about", app)
    swipe(-200)
    ui.check("no further", title(app) == about and off(before, shot("settings-about-still", app)) < 400, title(app))
    p.terminate()
    p.wait(5)


def appstore():
    app = "org.shelf.appstore"
    fixture = Path(__file__).resolve().parents[2] / "apps/appstore/tests/fixtures/appstream.xml"
    env["SHELF_APPSTORE_APPSTREAM"] = str(fixture)
    p = start(app, "shelf-appstore", "--standalone", "--demo", "--offline", "--page", "category:Graphics")
    ui.pointer("move", *map(round, inside(app, 0.65, 0.75)))
    time.sleep(0.5)
    graphics = shot("appstore-page", app)
    swipe(-260)
    ui.check("nothing to go forward to", off(graphics, shot("appstore-still", app)) < 400)
    before, now = halfway(app, "appstore", 1)
    ui.check("the page goes with the fingers", off(before, now) > 3000, off(before, now))
    start_page = shot("appstore-back", app)
    ui.check("back to Discover", off(graphics, start_page) > 5000, off(graphics, start_page))
    swipe(-300)
    ui.check("and forward again", ui.wait_for(lambda: off(graphics, shot("appstore-forward", app)) < 600, 4), off(graphics, shot("appstore-forward", app)))
    p.terminate()
    p.wait(5)


time.sleep(3)
ui.hold_pointer()
os.environ["PATH"] = env["PATH"]
for part in PARTS:
    {"finder": finder, "settings": settings, "appstore": appstore}[part]()
ui.finish()
