#!/usr/bin/env python3
"""What a Mac user's hands expect of Finder and of the files on the desktop (IDEA2.0 12.3, 5.13, 6.1): Cmd+click, Shift+click, type to
select, Return renames, Cmd+Down/Up, Cmd+Delete and Undo, rubber band, grey selection behind other windows, sidebar sections. What is
selected is told by what Cmd+Delete takes. What Shelf doesn't have is printed as "missing" and doesn't fail. Nested home only.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/finder-habits.py dark' SHOT_APP_WAIT=250 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-finder"""
import os
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
META, SHIFT, CTRL, BACK = 125, 42, 29, 14
HOME = os.environ["HOME"]
assert HOME != os.environ.get("SHELF_REAL_HOME"), "nested session only"
NAMES = ["alpha.txt", "bravo.txt", "charlie.txt", "delta.txt", "echo.txt"]


def fill(folder):
    os.makedirs(folder, exist_ok=True)
    for n in NAMES:
        open(f"{folder}/{n}", "w").write(n)


def held(keys, *cmd):
    ui.pointer(*sum((["keydown", k] for k in keys), []), *cmd, *sum((["keyup", k] for k in reversed(keys)), []))
    time.sleep(0.4)


def left(folder):
    return sorted(n for n in os.listdir(folder) if n in NAMES)


def picked(folder):
    """what is selected: Cmd+Delete takes it (keyd types Shift+Home, Backspace), Cmd+Z brings it back"""
    before = left(folder)
    ui.pointer("keydown", SHIFT, "key", 102, "keyup", SHIFT, "key", BACK)
    ui.wait_for(lambda: left(folder) != before, 3)
    now = None
    while now != left(folder):             # all of them: an Undo before the Trash is done means the command before it
        now = left(folder)
        time.sleep(0.7)
    gone = sorted(set(before) - set(left(folder)))
    held([CTRL], "key", 44)
    ui.check("  Undo brings them back", ui.wait_for(lambda: left(folder) == before, 5), left(folder)) if gone else None
    time.sleep(0.8)
    return [n.split(".")[0] for n in gone]


def missing(name, has, detail=""):
    print(f"{'has it ' if has else 'missing'} {name}: {detail}", flush=True)


ui.hold_pointer()
DESK = os.path.dirname(HOME) + "/desktop"     # where kwin-shot.sh puts it
fill(DESK)
time.sleep(6)

# ---- Finder
WORK = HOME + "/Work"
fill(WORK)
os.makedirs(WORK + "/Folder")
finder = subprocess.Popen([f"{ui.BUILD}/bin/shelf-finder", "--view", "list", WORK])
time.sleep(5)
ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.finder')) w.frameGeometry = {x: 60, y: 60, width: 860, height: 560}")
time.sleep(1)
tree = lambda: list(a11y.walk(a11y.app("finder")))  # noqa: E731


def where(name, app="finder", origin=None):
    w = origin or ui.window("org.shelf.finder", 0)
    hits = [b for _, r, n, _, b in a11y.walk(a11y.app(app)) if (n == name or n.startswith(name + ",") or n.startswith(name + " ")) and b[2] > 0 and b[1] >= 0]
    if not hits:
        return None
    b = min(hits, key=lambda b: b[2] * b[3])
    return round(w[0] + b[0] + min(b[2] / 2, 60)), round(w[1] + b[1] + b[3] / 2)


at = {n: where(n) for n in NAMES}
if None in at.values():
    print("names:", sorted({(r, n) for _, r, n, _, b in tree() if n})[:60], flush=True)
ui.check("the files can be found by a screen reader", None not in at.values(), at)
ui.click(*at["alpha.txt"])
ui.check("a click selects", picked(WORK) == ["alpha"])
ui.click(*at["alpha.txt"])
held([META], "move", *at["charlie.txt"], "wait", 100, "click")
ui.capture(f"finder-{MODE}-cmdclick")
g = ui.window("org.shelf.finder", 0)
ui.check("Cmd+click adds", (r := picked(WORK)) == ["alpha", "charlie"], r)
ui.check("and doesn't move the window", ui.window("org.shelf.finder", 0) == g)
ui.click(*at["alpha.txt"])
held([META], "move", *at["charlie.txt"], "wait", 100, "click", "wait", 600, "click")
ui.check("a second Cmd+click takes it out again", (r := picked(WORK)) == ["alpha"], r)
ui.click(*at["bravo.txt"])
held([SHIFT], "move", *at["delta.txt"], "wait", 100, "click")
ui.check("Shift+click selects up to there", (r := picked(WORK)) == ["bravo", "charlie", "delta"], r)
ui.click(*at["alpha.txt"])
ui.type_text("de")
time.sleep(0.6)
ui.check("typing selects by name", (r := picked(WORK)) == ["delta"], r)
ui.click(*at["echo.txt"])
time.sleep(0.8)
ui.key(ui.RETURN, 0.6)
ui.type_text("zulu")
ui.key(ui.RETURN, 1)
ui.check("Return renames, the ending stays", os.path.exists(WORK + "/zulu.txt"), os.listdir(WORK))
os.path.exists(WORK + "/zulu.txt") and os.rename(WORK + "/zulu.txt", WORK + "/echo.txt")
time.sleep(1.5)

# the selection's colour: accent with the keys, grey behind another window
ui.click(*at["bravo.txt"])
time.sleep(0.5)
px = lambda name: np.asarray(Image.open(ui.capture(name)).convert("RGB")).astype(int)[at["bravo.txt"][1] - 7, at["bravo.txt"][0] + 170]  # noqa: E731
front = px(f"finder-{MODE}-front")
other = subprocess.Popen([f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", "org.shelf.calculator", "--title", "Other"], stdout=subprocess.DEVNULL)
ui.window("Other")
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('Other')) w.frameGeometry = {x: 950, y: 500, width: 300, height: 200}")
time.sleep(1)
back = px(f"finder-{MODE}-behind")
ui.check("the selection is accent in front and grey behind", np.ptp(front) > 80 and np.ptp(back) < 25, (list(front), list(back)))
other.kill()
time.sleep(0.8)

ui.click(*at["alpha.txt"])
folder = where("Folder")
ui.click(*folder)
held([CTRL], "key", 107)               # as keyd sends Cmd+Down, and Cmd+Up below
time.sleep(1.2)
title = lambda: ui.kwin_js("print(workspace.windowList().filter(w => w.resourceClass.includes('org.shelf.finder')).map(w => w.caption).join('|'))")  # noqa: E731
ui.check("Cmd+Down opens the folder", title().startswith("Folder"), title())
held([CTRL], "key", 102)
time.sleep(1.2)
ui.check("Cmd+Up goes back up", title().startswith("Work"), title())

# rubber band in the icon view
held([CTRL], "key", 2)
time.sleep(1.2)
w = ui.window("org.shelf.finder", 0)
ui.pointer("move", w[0] + w[2] - 12, w[1] + w[3] - 40, "wait", 80, "down", "wait", 60, *sum((["move", w[0] + w[2] - 12 - (w[2] - 240) * i / 20, w[1] + w[3] - 40 - (w[3] - 110) * i / 20, "wait", 16] for i in range(1, 21)), []), "wait", 200)
ui.pointer("up")
ui.capture(f"finder-{MODE}-band")
r = picked(WORK)
ui.check("a rubber band selects", len(r) >= 3, r)
if os.path.exists(HOME + "/.local/share/Trash/files/Folder"):
    print("the folder went along", flush=True)

# a section of the sidebar closes on the chevron that shows under the pointer, and Finder remembers it
fav = where("Favorites")
ui.check("the sidebar's sections can be found by a screen reader", fav is not None)
if fav:
    rows = where("Downloads"), where("Locations")
    g = ui.window("org.shelf.finder", 0)
    ui.move(fav[0], fav[1])
    time.sleep(0.5)
    ui.capture(f"finder-{MODE}-section")
    x = g[0] + 158 - 22      # the chevron; right of it is the scroll bar when the rows need one
    ui.click(x, fav[1] + 8)
    time.sleep(0.8)
    ui.capture(f"finder-{MODE}-section-closed")
    ui.check("a sidebar section closes", rows[0] and where("Downloads") is None and where("Locations")[1] < rows[1][1] - 100, where("Locations"))
    ui.check("and stays so", ui.wait_for(lambda: "Favorites" in open(os.environ["XDG_CONFIG_HOME"] + "/shelf/finder.json").read(), 5))
    ui.click(x, fav[1] + 8)
    time.sleep(0.8)
    ui.check("and opens again", (where("Downloads"), where("Locations")) == rows, where("Downloads"))
finder.kill()
time.sleep(1)

# ---- the desktop's files
screen = [0, 0, 0, 0]
desk = {n: where(n, "shell", screen) for n in NAMES}
if None in desk.values():
    print("names:", sorted({(r, n) for _, r, n, _, b in a11y.walk(a11y.app("shell")) if n})[:60], flush=True)
ui.check("the desktop's files can be found by a screen reader", None not in desk.values(), desk)
ui.click(*desk["alpha.txt"])
ui.check("desktop: a click selects", (r := picked(DESK)) == ["alpha"], r)
ui.click(*desk["alpha.txt"])
held([META], "move", *desk["charlie.txt"], "wait", 100, "click")
ui.capture(f"desktop-{MODE}-cmdclick")
ui.check("desktop: Cmd+click adds", (r := picked(DESK)) == ["alpha", "charlie"], r)
ui.click(*desk["alpha.txt"])
held([SHIFT], "move", *desk["bravo.txt"], "wait", 100, "click")
ui.check("desktop: Shift+click adds", (r := picked(DESK)) == ["alpha", "bravo"], r)
ui.click(*desk["alpha.txt"])
time.sleep(0.6)
ui.type_text("de")
time.sleep(0.6)
ui.capture(f"desktop-{MODE}-typed")
ui.check("desktop: typing selects by name", (r := picked(DESK)) == ["delta"], r)
ui.click(*desk["echo.txt"])
time.sleep(0.8)
ui.key(ui.RETURN, 0.6)
ui.type_text("zulu")
ui.key(ui.RETURN, 1)
ui.check("desktop: Return renames, the ending stays", os.path.exists(DESK + "/zulu.txt"), os.listdir(DESK))
ql = subprocess.Popen([f"{ui.BUILD}/bin/shelf-quicklook"])
time.sleep(2)
ui.click(*desk["bravo.txt"])
held([CTRL], "key", 21)
ui.check("desktop: Cmd+Y opens Quick Look", ui.window("quicklook", 6) is not None or ui.window("bravo", 1) is not None)
ui.capture(f"desktop-{MODE}-quicklook")
ui.key(ui.ESC, 0.8)
ql.kill()
missing("Use Stacks in the desktop's menu", "Use Stacks" in open(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))) + "/shell/desktop/DesktopIcons.qml").read())
ui.finish()
