#!/usr/bin/env python3
"""Cmd+Z takes back what was done last and nothing else: while a job still runs, across Finder and the desktop, and after Finder
was closed. Throwaway files in the nested session only.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/undo-busy.py dark' SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-undo"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
HOME = os.environ["HOME"]
assert HOME != os.environ.get("SHELF_REAL_HOME"), "nested session only"
CTRL, SHIFT, BACK, A, Z = 29, 42, 14, 30, 44
DESK, WORK = os.path.dirname(HOME) + "/desktop", HOME + "/Work"
MANY = int(os.environ.get("UNDO_MANY", 1200))   # still being moved after three presses: one that comes later is an Undo of its own


def write(path, text):
    with open(path, "w") as f:
        f.write(text)


def held(keys, *cmd):
    ui.pointer(*sum((["keydown", k] for k in keys), []), *cmd, *sum((["keyup", k] for k in reversed(keys)), []))


def where(app, name, origin=(0, 0)):
    hits = [b for _, r, n, _, b in a11y.walk(a11y.app(app)) if (n == name or n.startswith((name + ",", name + " "))) and b[2] > 0 and b[1] >= 0]
    b = min(hits, key=lambda b: b[2] * b[3])
    return round(origin[0] + b[0] + min(b[2] / 2, 60)), round(origin[1] + b[1] + b[3] / 2)


def in_finder(name):
    ui.click(*where("finder", name, ui.window("org.shelf.finder", 0)))
    time.sleep(0.4)


def on_desktop(name):
    ui.click(*where("shell", name))
    time.sleep(0.4)


def finder_front():
    g = ui.window("org.shelf.finder", 0)
    ui.click(g[0] + g[2] / 2, g[1] + g[3] - 30)
    time.sleep(0.5)


def files(folder):
    return sorted(os.listdir(folder))


def rename(new):
    ui.key(ui.RETURN, 0.7)
    ui.type_text(new)
    ui.key(ui.RETURN, 0.9)


def undo(times=1):
    for _ in range(times):
        held([CTRL], "key", Z)
    time.sleep(0.2)


def redo():
    held([CTRL, SHIFT], "key", Z)
    time.sleep(0.2)


def trash():
    held([SHIFT], "key", 102)             # as keyd types Cmd+Delete
    ui.pointer("key", BACK)


ui.hold_pointer()
os.makedirs(WORK + "/zz")
write(WORK + "/aaa.txt", "aaa")
for i in range(MANY):
    write(f"{WORK}/zz/f{i}", str(i))
os.makedirs(DESK, exist_ok=True)
write(DESK + "/desk.txt", "desk")
time.sleep(6)
finder = subprocess.Popen([f"{ui.BUILD}/bin/shelf-finder", "--view", "list", WORK])
ui.window("org.shelf.finder", 15)
ui.kwin_js("for (const w of workspace.windowList()) if (String(w.resourceClass).includes('shelf.finder')) w.frameGeometry = {x: 100, y: 100, width: 800, height: 600}")
time.sleep(3)

in_finder("aaa.txt")
rename("bbb")
ui.check("a rename first", files(WORK) == ["bbb.txt", "zz"], files(WORK))
in_finder("zz")
held([CTRL], "key", 107)                  # Cmd+Down: into the folder
time.sleep(1.5)
held([CTRL], "key", A)
time.sleep(0.3)
trash()
ui.wait_for(lambda: len(files(WORK + "/zz")) < MANY, 5)
left = len(files(WORK + "/zz"))
undo(3)
ui.check("Undo was pressed in the middle of the job", 0 < left < MANY, left)
ui.check("everything comes back", ui.wait_for(lambda: len(files(WORK + "/zz")) == MANY, 40), len(files(WORK + "/zz")))
time.sleep(1.5)
ui.check("as it was", all(open(f"{WORK}/zz/f{i}").read() == str(i) for i in range(MANY)))
ui.check("and the rename before it stays", files(WORK) == ["bbb.txt", "zz"], files(WORK))
ui.capture(f"undo-{MODE}-finder")

# the desktop did something last: Cmd+Z in Finder takes that back, not Finder's rename
on_desktop("desk.txt")
trash()
ui.check("the desktop's file is in the Trash", ui.wait_for(lambda: "desk.txt" not in files(DESK), 5))
time.sleep(0.5)
finder_front()
undo()
ui.check("Cmd+Z in Finder brings it back", ui.wait_for(lambda: "desk.txt" in files(DESK), 5))
time.sleep(0.8)
ui.check("Finder's rename stays", files(WORK) == ["bbb.txt", "zz"], files(WORK))
redo()
ui.check("Shift+Cmd+Z in Finder does it again", ui.wait_for(lambda: "desk.txt" not in files(DESK), 5))
undo()
ui.wait_for(lambda: "desk.txt" in files(DESK), 5)

# and the other way round
time.sleep(1)
on_desktop("desk.txt")
undo()
ui.check("on the desktop, Cmd+Z then takes back Finder's rename", ui.wait_for(lambda: files(WORK) == ["aaa.txt", "zz"], 5), files(WORK))
redo()
ui.check("and Shift+Cmd+Z does it again", ui.wait_for(lambda: files(WORK) == ["bbb.txt", "zz"], 5), files(WORK))

# Finder is closed: what it did last can't be taken back any more, and nothing older is instead
on_desktop("desk.txt")
rename("table")
ui.check("a rename on the desktop", "table.txt" in files(DESK), files(DESK))
finder_front()
held([CTRL, SHIFT], "key", 49)            # Shift+Cmd+N
ui.check("a new folder in Finder", ui.wait_for(lambda: "untitled folder" in files(WORK + "/zz") + files(WORK), 5))
time.sleep(1)
finder.terminate()
finder.wait(5)
time.sleep(1)
on_desktop("table.txt")
undo()
time.sleep(1)
ui.check("then the desktop's older rename stays", "table.txt" in files(DESK), files(DESK))
rename("chair")
undo()
ui.check("a newer one is taken back", ui.wait_for(lambda: "table.txt" in files(DESK), 5), files(DESK))
ui.capture(f"undo-{MODE}-desktop")
ui.finish()
