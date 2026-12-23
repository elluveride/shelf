#!/usr/bin/env python3
"""The green button's tile menu in the nested KWin, on a decorated window and on Shelf's own apps:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_APP_CMD='python3 tools/dev/tile-menu.py dark' SHOT_APP_WAIT=90 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-tilemenu"""
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
W, H = json.loads(ui.kwin_js("const g = workspace.activeScreen.geometry; print(JSON.stringify([g.width, g.height]))"))
FINDER = ("Finder", 26 + 46, 26)          # light centres in the window (tokens trafficLight.*)
procs = []


def start(*cmd):
    procs.append(subprocess.Popen(cmd, start_new_session=True))


def menu():
    """[x, y, w, h] of the tile menu, or None."""
    out = ui.kwin_js('for (const w of workspace.windowList()) if (!w.deleted && !w.hidden && w.resourceClass.includes("shelf") && w.layer >= 8 '
                     '&& w.frameGeometry.width > 150 && w.frameGeometry.width < 230 && w.frameGeometry.height > 60) '
                     '{ const g = w.frameGeometry; print(JSON.stringify([g.x, g.y, g.width, g.height])); break }')
    return json.loads(out.splitlines()[-1]) if out else None


def front(match):
    ui.kwin_js(f'for (const w of workspace.windowList()) if ((w.resourceClass + " " + w.caption).includes("{match}")) workspace.activeWindow = w')
    time.sleep(0.4)


def hover_green(match, dx, dy):
    front(match)
    x, y, _, _ = ui.window(match)
    ui.move(x + 300, y + 200)
    ui.move(x + dx, y + dy, 1.0)
    return menu()


def cell(m, row, col):
    """Centre of a choice: row 0 Move & Resize, row 1 Fill & Arrange."""
    return m[0] + 8 + 44 * col + 22, m[1] + 8 + 22 + row * (32 + 22) + 16


def near(a, b):
    return all(abs(p - q) <= 2 for p, q in zip(a, b))


kc = f"{ui.BUILD}/bin/shelf-keycatcher"
if not os.access(kc, os.X_OK):
    subprocess.run(["bash", f"{ui.HERE}/keycatcher/build.sh", kc], check=True, stdout=subprocess.DEVNULL)
ui.hold_pointer()
start(kc, "--app-id", "zen", "--title", "Decorated")
start(f"{ui.BUILD}/bin/shelf-finder")
ui.check("windows are up", ui.window("Decorated") and ui.window("inder", 20))
time.sleep(2)
top = 24   # menu bar
area = json.loads(ui.kwin_js("const g = workspace.clientArea(KWin.MaximizeArea, workspace.activeScreen, workspace.currentDesktop); "
                             "print(JSON.stringify([g.x, g.y, g.width, g.height]))"))
ax, ay, aw, ah = area

m = hover_green("Decorated", 62, 16)
ui.check("decorated: hovering opens the menu", m is not None, m)
ui.capture(f"tilemenu-{MODE}-1-decorated")
ui.move(m[0] + 60, m[1] + 60, 0.6)
ui.check("it stays while the pointer is in it", menu() is not None)
ui.move(m[0] + 500, m[1] + 300, 1.0)
ui.check("it goes when the pointer leaves", menu() is None)

m = hover_green("Decorated", 62, 16)
ui.click(*cell(m, 0, 0), 0.9)
g = ui.window("Decorated")
ui.check("Left", near(g, [ax, ay, aw / 2, ah]), g)
ui.check("the menu is gone after a choice", menu() is None)

m = hover_green("inder", FINDER[1], FINDER[2])
ui.check("Finder: hovering opens the menu", m is not None, m)
ui.capture(f"tilemenu-{MODE}-2-finder")
if m:
    ui.click(*cell(m, 1, 1), 1.0)   # Left & Right: Finder left, the other window right
    f, d = ui.window("inder"), ui.window("Decorated")
    ui.check("Left & Right", near(f, [ax, ay, aw / 2, ah]) and near(d, [ax + aw / 2, ay, aw / 2, ah]), (f, d))
    ui.capture(f"tilemenu-{MODE}-3-left-right")
    m = hover_green("inder", FINDER[1], FINDER[2])
    ui.click(*cell(m, 1, 0), 1.0)
    ui.check("Fill", near(ui.window("inder"), [ax, ay, aw, ah]), ui.window("inder"))
    m = hover_green("inder", FINDER[1], FINDER[2])
    ui.click(*cell(m, 0, 1), 1.0)
    ui.check("Right, from filled", near(ui.window("inder"), [ax + aw / 2, ay, aw / 2, ah]), ui.window("inder"))

# held: the menu opens without the wait, and letting go is not a click
front("Decorated")
x, y, _, _ = ui.window("Decorated")
ui.pointer("move", x + 40, y + 200, "wait", 300, "move", x + 62, y + 16, "wait", 60, "down", "wait", 700, "up")
time.sleep(0.5)
full = 'for (const w of workspace.windowList()) if (w.caption.includes("Decorated")) print(w.fullScreen)'
ui.check("decorated: holding opens it", menu() is not None)
ui.check("letting go doesn't go full screen", ui.kwin_js(full) == "false")
m = menu()
if m:
    ui.click(m[0] + 60, m[1] + m[3] - 8 - 12, 1.8)
    ui.check("Full Screen", ui.kwin_js(full) == "true")
    ui.pointer("keydown", 29, "keydown", 125, "key", 33, "keyup", 125, "keyup", 29)
    time.sleep(1.8)
    ui.check("and back", ui.kwin_js(full) == "false")
front("Decorated")
x, y, _, _ = ui.window("Decorated")
ui.click(x + 62, y + 16, 1.8)
ui.check("a quick click still goes full screen", ui.kwin_js(full) == "true")
ui.check("without the menu", menu() is None)
for p in procs:
    os.killpg(p.pid, 15)
ui.finish()
