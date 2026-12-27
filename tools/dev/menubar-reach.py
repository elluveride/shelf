#!/usr/bin/env python3
"""What the menu bar hides for want of room is still within reach: an app with many long menus takes the room, and every item of
Shelf's own that goes has its control in Control Center (Spotlight: its key), found and pressed through the names a screen reader gets.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_W=1024 SHOT_H=700 SHOT_APP_CMD='python3 tools/dev/menubar-reach.py dark' SHOT_APP_WAIT=90 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-reach -- --demo"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
OWN = ["Focus", "Switch User", "Battery", "Wi-Fi", "Spotlight", "Control Center", "Jarvis"]


def names(frame):
    """{name: middle} of what a surface shows"""
    out = {}
    for node, role, name, _, _ in a11y.walk(a11y.app("shell")):
        if role == "frame" and name == frame:
            for _, r, n, _, b in a11y.walk(node):
                if n and r != "frame" and b[2] > 0:
                    out.setdefault(n, (b[0] + b[2] / 2, b[1] + b[3] / 2))
    return out


ui.hold_pointer()
time.sleep(6)
before = names("shelf-menubar")
print("bar:", list(before), flush=True)
mine = [n for n in OWN if n in before]
ui.check("the bar's items have names", {"Wi-Fi", "Spotlight", "Control Center", "Jarvis"} <= set(mine), mine)
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", os.path.dirname(os.path.abspath(__file__)) + "/long-menus.qml"], env=dict(os.environ, QT_QPA_PLATFORMTHEME="kde"))
ui.window("Long menus", 15)
time.sleep(3)
after = names("shelf-menubar")
ui.capture(f"reach-{MODE}-squeezed")
hidden = [n for n in mine if n not in after]
ui.check("some are hidden now", len(hidden) > 0, hidden)
ui.check("Control Center and the clock stay", "Control Center" in after and any(":" in n for n in after), list(after)[-4:])
ui.click(*after["Control Center"])
time.sleep(1.5)
cc = names("shelf-cc")
ui.capture(f"reach-{MODE}-control-center")
print("Control Center:", list(cc), flush=True)
for n in hidden:
    if n == "Spotlight":
        continue                 # Cmd+Space, below
    if n == "Jarvis":
        continue                 # in Spotlight
    if n == "Battery":
        continue                 # as on macOS not there from the start: among the controls to add, below
    ui.check(f"{n} is in Control Center", any(c.startswith(n) for c in cc))
if "Battery" in hidden:
    x, y = cc["Edit Controls"]
    ui.click(x, y + 28)          # the surface starts below the menu bar
    time.sleep(1.5)
    ui.type_text("battery")
    time.sleep(1)
    ui.capture(f"reach-{MODE}-gallery")
    found = [n for n in names("shelf-cc") if "Battery" in n]
    ui.check("Battery can be added to Control Center", len(found) > 0, found or list(names("shelf-cc"))[:30])
    ui.key(ui.ESC, 0.6)
ui.shell("CloseAll")
time.sleep(0.6)
if "Spotlight" in hidden:
    ui.pointer("keydown", 125, "key", 57, "keyup", 125)
    time.sleep(1.2)
    ui.check("Spotlight opens by its key", len(names("shelf-spotlight")) > 0, list(names("shelf-spotlight"))[:6])
app.kill()
ui.finish()
