#!/usr/bin/env python3
"""An app's menu acts on the window it was opened over: when that one dies while the menu is open or the chosen item blinks, the
menu goes away and the window behind keeps living. In the nested KWin only:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/menu-target.py' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-menutarget"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

ENTER = 28
MENU = sys.argv[1] if len(sys.argv) > 1 else "4"     # Window, whose first item is Minimize
procs = []


def window(name):
    q = f"{ui.OUT}/{name}.qml"
    with open(q, "w") as f:
        f.write('import QtQuick\nimport QtQuick.Window\nWindow { width: 500; height: 300; visible: true; title: "%s" }\n' % name)
    p = subprocess.Popen(["/usr/lib/qt6/bin/qml", q], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(p)
    ui.check(f"{name} is up", ui.window(name))
    time.sleep(0.8)
    return p


def alive(name):
    return ui.kwin_js(f"print(workspace.windowList().some(w => w.caption == '{name}'))") == "true"


def menu_open():
    """the strip under the menu bar where the menu drops down differs from the same without it"""
    now = Image.open(ui.capture("mt-now")).convert("RGB").crop(STRIP)
    return sum(ImageChops.difference(now, without).convert("L").point(lambda v: 255 if v > 24 else 0).histogram()[255:]) > 1500


STRIP = (60, 34, 600, 190)
ui.hold_pointer()
time.sleep(1)
behind = window("mt-behind")
for how, delay in (("open", None), ("blinking", 0.03), ("blinking a bit later", 0.08)):
    front = window("mt-front")
    without = Image.open(ui.capture("mt-without")).convert("RGB").crop(STRIP)
    ui.shell("OpenMenuAt", MENU)
    time.sleep(0.6)
    ui.check(f"{how}: the menu is there", menu_open())
    if delay is not None:
        # "Close Window"-like items are found by the keyboard: the first item of the menu
        ui.pointer("key", 108, "key", ENTER)
        time.sleep(delay)
    front.kill()
    front.wait()
    time.sleep(1.2)
    ui.check(f"{how}: the menu closed with its window", not menu_open())
    ui.check(f"{how}: the window behind is untouched",
             alive("mt-behind") and ui.kwin_js("print(workspace.windowList().find(w => w.caption == 'mt-behind').minimized)") == "false")
    ui.shell("CloseAll")
behind.kill()
ui.finish()
