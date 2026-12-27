#!/usr/bin/env python3
"""What a Mac user's hands expect of windows (IDEA2.0 12.3 "Windows"): resizing from just outside the edge, a double-click on an edge,
snapping, cascading, Close All and Minimize All. What Shelf doesn't do is printed as "missing" and doesn't fail.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/window-habits.py' SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-habits"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

SHIFT, ALT, CTRL = 42, 56, 29


def app(title, app_id="org.shelf.textedit"):
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", app_id, "--title", title], stdout=subprocess.PIPE, text=True)
    assert ui.window(title), title
    time.sleep(0.6)
    return p


def place(title, x, y, w, h):
    ui.kwin_js(f"for (const w of workspace.windowList()) if (w.caption.includes('{title}')) {{ w.frameGeometry = {{x: {x}, y: {y}, width: {w}, height: {h}}}; workspace.activeWindow = w }}")
    time.sleep(0.6)
    return ui.window(title)


def drag(x, y, dx, dy, *held):
    down, up = sum((["keydown", k] for k in held), []), sum((["keyup", k] for k in held), [])
    ui.pointer("move", x - 9, y - 9, "wait", 60, "move", x, y, "wait", 100, *down, "wait", 60, "down", "wait", 60,
               *sum((["move", x + dx * i / 10, y + dy * i / 10, "wait", 25] for i in range(1, 11)), []), "wait", 120, "up", "wait", 60, *up)
    time.sleep(0.5)


def minimized():
    return ui.kwin_js("print(workspace.windowList().filter(w => w.caption.startsWith('Win') && w.minimized).length)")


def missing(name, has, detail=""):
    print(f"{'has it ' if has else 'missing'} {name}: {detail}", flush=True)


ui.hold_pointer()
time.sleep(5)   # until the menu bar and the Dock have their room
one = app("Win One")
a = ui.window("Win One")
two = app("Win Two")
b = ui.window("Win Two")
ui.check("a second window cascades from the first", 0 < b[0] - a[0] < 80 and 0 < b[1] - a[1] < 80, (a, b))
place("Win Two", 900, 100, 400, 300)

g = place("Win One", 300, 200, 400, 300)
drag(g[0] + g[2] + 3, 350, 80, 0)
r = ui.window("Win One")
ui.check("resize from 3 px outside the right edge", r == [300, 200, 480, 300], r)
g = place("Win One", 300, 200, 400, 300)
drag(g[0] - 3, g[1] + g[3] + 3, -60, 50)
r = ui.window("Win One")
ui.check("and from outside a corner", r == [240, 200, 460, 350], r)

place("Win One", 300, 200, 400, 300)
ui.pointer("move", 500, 505, "wait", 60, "move", 500, 502, "wait", 120, "click", "wait", 90, "click")
time.sleep(1)
r = ui.window("Win One")
ui.check("a double-click on the bottom edge takes it to the bottom of the screen", r[1] + r[3] > 780 and r[0] == 300 and r[2] == 400, r)
missing("and only that edge moves", r[1] == 200, r)
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('Win One')) w.setMaximize(false, false)")

place("Win One", 300, 200, 400, 300)
drag(702, 350, 80, 0, ALT)
r = ui.window("Win One")
missing("Option resizes from the centre", r == [220, 200, 560, 300], r)
place("Win One", 300, 200, 400, 300)
drag(702, 502, 80, 0, SHIFT)
r = ui.window("Win One")
missing("Shift keeps the proportions", abs(r[2] / r[3] - 4 / 3) < 0.02 and r[2] != 400, r)

g = place("Win One", 300, 200, 400, 300)


def genie(*held):
    """seconds the window takes to the Dock"""
    down, up = sum((["keydown", k] for k in held), []), sum((["keyup", k] for k in held), [])
    ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.startsWith('Win One')) { w.minimized = false; workspace.activeWindow = w }")
    time.sleep(1.5)
    ui.pointer(*down, "move", g[0] + 40, g[1] + 15, "wait", 150, "click", "wait", 60, *up)
    t = time.time()
    ui.wait_for(lambda: "shelf-genie" in ui.effects_active(), 1)
    ui.wait_for(lambda: "shelf-genie" not in ui.effects_active(), 12)
    return time.time() - t


quick, slow = genie(), genie(SHIFT)
ui.check("Shift+click on minimize plays Genie in slow motion", quick < 1.5 and slow > 3, f"{quick:.1f} s, {slow:.1f} s")
ui.kwin_js("for (const w of workspace.windowList()) w.minimized = false")
time.sleep(1)
place("Win One", 300, 200, 400, 300)
drag(500, 215, 193, 0)               # its right edge comes to 893, 7 px short of the other's left one
r = ui.window("Win One")
ui.check("a dragged window snaps to its neighbour", r[0] + r[2] == 900, r)

ui.pointer("keydown", 125, "keydown", ALT, "key", 50, "keyup", ALT, "keyup", 125)
time.sleep(1.5)
ui.check("Opt+Cmd+M minimizes every window of the app", minimized() == "2", minimized())
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.startsWith('Win')) { w.minimized = false; workspace.activeWindow = w }")
other = app("Another App", "org.shelf.calculator")
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.startsWith('Win One')) workspace.activeWindow = w")
time.sleep(1)
ui.pointer("keydown", CTRL, "keydown", ALT, "key", 17, "keyup", ALT, "keyup", CTRL)   # as keyd sends Opt+Cmd+W
time.sleep(1)
asked = []
for p in (one, two, other):          # the stand-in writes "close" and stays
    p.kill()
    asked.append(p.communicate()[0].split().count("close"))
ui.check("Opt+Cmd+W closes every window of the app and no other's", asked == [1, 1, 0], asked)
ui.finish()
