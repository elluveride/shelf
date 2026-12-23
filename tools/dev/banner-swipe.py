#!/usr/bin/env python3
"""Swiping notification banners away in the nested KWin (mouse drag and touchpad scroll):
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_APP_CMD='python3 tools/dev/banner-swipe.py dark' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-swipe"""
import os
import subprocess
import sys
import time

import dbus

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
bus = dbus.SessionBus()
notes = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications"),
                       "org.freedesktop.Notifications")
SCREEN_W = int(ui.kwin_js("print(workspace.activeScreen.geometry.width)"))
X, Y = SCREEN_W - 200, 75   # on the newest banner
closed = []


def notify(title, body="Tempo run moved to 6:15 AM tomorrow.", timeout=0):
    n = int(notes.Notify("Messages", 0, "org.shelf.textedit", title, body, [], {"suppress-sound": True}, timeout))
    time.sleep(0.9)
    return n


def banner():
    """Is a banner on screen? Its surface is only mapped while there is one."""
    return ui.kwin_js('let n = 0; for (const w of workspace.windowList()) if (!w.deleted && !w.hidden && w.resourceClass.includes("shelf") '
                      '&& w.frameGeometry.width < 400 && w.frameGeometry.x > 900 && w.frameGeometry.y < 60 && w.layer >= 8) ++n; print(n)') != "0"


def scroll(*args):
    subprocess.run([sys.executable, f"{ui.HERE}/gesture.py", "scroll", *map(str, args)], check=True)


ui.hold_pointer()
ui.move(300, 500)
notify("Spring back")
ui.check("banner is up", banner())
steps = []
for i in range(1, 9):
    steps += ["move", X + i * 10, Y, "wait", 30]
p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, ["move", X, Y, "wait", 200, "down", "wait", 60, *steps, "wait", 1500, "up"])])
time.sleep(1.2)
ui.capture(f"banner-{MODE}-1-following")
p.wait()
time.sleep(0.8)
ui.check("a short drag springs back", banner())
ui.capture(f"banner-{MODE}-2-back")

ui.pointer("drag", X, Y, X + 170, Y, 20)
time.sleep(0.7)
ui.check("a long drag dismisses", not banner())

ui.move(300, 500)
notify("Flick")
ui.pointer("move", X, Y, "wait", 150, "down", "wait", 40, "move", X + 25, Y, "wait", 16, "move", X + 50, Y, "wait", 16, "move", X + 75, Y,
           "wait", 8, "up")
time.sleep(0.7)
ui.check("a flick dismisses", not banner())

ui.move(300, 500)
notify("To the left")
ui.pointer("drag", X, Y, X - 150, Y, 12)
time.sleep(0.6)
ui.check("a drag to the left springs back", banner())

ui.move(X, Y)
scroll(60, 0, "--steps", 12, "--interval", 16)
time.sleep(0.9)
ui.check("a short two-finger swipe springs back", banner())
scroll(-200, 0, "--steps", 20)
time.sleep(0.8)
ui.check("two fingers to the left do nothing", banner())
scroll(200, 0, "--steps", 20)
time.sleep(0.9)
ui.check("a two-finger swipe to the right dismisses (natural scrolling)", not banner())
ui.move(300, 500)
notify("Traditional")
ui.move(X, Y)
scroll(200, 0, "--steps", 20, "--traditional")
time.sleep(0.9)
ui.check("the same without natural scrolling", not banner())

ui.move(300, 500)
a, b = notify("Below"), notify("On top")
ui.pointer("drag", X, Y, X + 170, Y, 20)
time.sleep(1.2)
ui.check("the other banner stays", banner())
ui.capture(f"banner-{MODE}-3-one-left")
ui.pointer("move", X, Y, "wait", 150, "click")
time.sleep(0.6)
ui.check("a click still works", not banner())
ui.shell("ToggleNotificationCenter")
time.sleep(1.0)
ui.capture(f"banner-{MODE}-4-in-notification-center")
ui.finish()
