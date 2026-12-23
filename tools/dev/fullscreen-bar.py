#!/usr/bin/env python3
"""The menu bar over a full-screen app, with the real pointer in the nested KWin:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_APP_CMD='python3 tools/dev/fullscreen-bar.py dark' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 \\
      SHELL_WRAP='env SHELF_SESSION=1' tools/dev/kwin-shot.sh build OUT dark-run-fsbar
FSBAR_LOCK_CMD: a full-screen client that locks the pointer (a game: pointer-lock-game.py), for the last part."""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
BAR = ('let n = 0; for (const w of workspace.windowList()) if (!w.deleted && w.resourceClass.includes("shelf") && !w.hidden '
       '&& w.layer >= 8 && w.frameGeometry.y === 0 && w.frameGeometry.width > 1000 && w.frameGeometry.height < 40) ++n; print(n)')


def bar():
    return ui.kwin_js(BAR) == "1"


def start(cmd):
    return subprocess.Popen(cmd, shell=isinstance(cmd, str), start_new_session=True)


def stop(p):
    os.killpg(p.pid, 15)
    p.wait()


ui.move(700, 450)
ui.pointer("move", 700, 200, "wait", 50, "move", 700, 0)
time.sleep(0.5)
ui.check("no overlay bar on the desktop", not bar())
ui.move(700, 450)

app = start(["/usr/lib/qt6/bin/qml", os.path.join(ui.HERE, "fullscreen-app.qml")])
ui.check("full-screen app is up", ui.window("Full Screen Test") is not None)
time.sleep(1.5)
ui.capture(f"fullscreen-{MODE}-1-hidden")
ui.check("no bar while the pointer is away", not bar())
ui.pointer("move", 700, 300, "wait", 30, "move", 700, 0, "wait", 20, "move", 700, 200)
time.sleep(0.4)
ui.check("passing over the edge doesn't bring it", not bar())
ui.pointer("move", 700, 40, "wait", 30, "down", "wait", 30, "move", 700, 0, "wait", 400, "move", 700, 60, "up")
time.sleep(0.2)
ui.check("a drag to the edge doesn't bring it", not bar())
ui.pointer("move", 700, 40, "wait", 30, "move", 700, 0)
time.sleep(0.9)
ui.check("resting on the edge brings it", bar())
ui.capture(f"fullscreen-{MODE}-2-bar")
ui.move(700, 12)
ui.check("it stays under the pointer", bar())
ui.move(700, 300, 1.0)
ui.check("it goes when the pointer leaves", not bar())
ui.capture(f"fullscreen-{MODE}-3-gone")

ui.pointer("move", 700, 40, "wait", 30, "move", 700, 0)
time.sleep(0.8)
ui.click(24, 12, 0.6)   # Apple menu
ui.pointer("move", 90, 236)
time.sleep(0.9)
ui.check("an open menu keeps it", bar())
ui.capture(f"fullscreen-{MODE}-4-menu")
ui.key(ui.ESC, 1.0)
ui.check("it goes with the menu", not bar())
ui.check("the app is in front again", "Full Screen Test" in ui.active_window(), ui.active_window())

ui.pointer("move", 700, 40, "wait", 30, "move", 700, 0)
time.sleep(0.8)
ui.click(int(os.environ.get("FSBAR_CC_X", "1241")), 12, 0.9)
ui.capture(f"fullscreen-{MODE}-5-cc")
ui.key(ui.ESC, 0.3)
ui.move(700, 400, 1.0)
ui.pointer("move", 700, 40, "wait", 30, "move", 700, 0)
time.sleep(0.8)
ui.check("bar is up before the app closes", bar())
stop(app)
time.sleep(1.2)
ui.check("it goes with the full-screen app", not bar())
ui.move(700, 400)

if os.environ.get("FSBAR_LOCK_CMD"):
    game = start(os.environ["FSBAR_LOCK_CMD"])
    ui.check("game is up", ui.window("Pointer Lock Test", 15) is not None)
    time.sleep(1.5)
    # one fakeinput run: its pointer goes when it exits, and the lock with it. Pushing up after the lock, then leaving.
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *"move 700 300 wait 100 move 710 310 wait 1200 move 700 0 wait 200 move 705 0 wait 2500".split()])
    time.sleep(2.6)
    ui.check("the game has the pointer", ui.kwin_js("print(workspace.cursorPos.y)") == "310")
    ui.check("never while the pointer is locked", not bar())
    ui.capture(f"fullscreen-{MODE}-6-game")
    p.wait()
    stop(game)
ui.finish()
