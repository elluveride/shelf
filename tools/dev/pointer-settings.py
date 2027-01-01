#!/usr/bin/env python3
"""Settings > Accessibility > Display: pointer size, colours and shake to locate, set by real clicks and seen on KWin's pointer.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/pointer-settings.py dark' SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-pointer"""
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
ICONS = os.environ["XDG_DATA_HOME"] + "/icons"
SHAKE = sum((["move", 500 + 260 * (s % 2 * (1 - i / 12) + (1 - s % 2) * i / 12), 860, "wait", 8] for s in range(9) for i in range(12)), [])


def centre(name, role=None):
    """of the control with this accessible name, on the screen"""
    w = ui.window("org.shelf.settings", 0) or ui.window("ettings", 0) or ui.window("Display", 0)
    for _, r, n, _, b in a11y.walk(a11y.app("settings")):
        if n.startswith(name) and b[2] > 0 and (r != "label" if role is None else role in r):
            return w[0] + b[0] + b[2] / 2, w[1] + b[1] + b[3] / 2
    return None


def press(name, role=None):
    ui.check(f"there is a control called {name}", ui.wait_for(lambda: centre(name, role) is not None, 6))
    ui.click(*map(round, centre(name, role)))
    time.sleep(0.8)


def pointer(name):
    """the pointer's pixels over the desktop's plain lower right"""
    ui.move(1300, 700)
    time.sleep(0.5)
    a = np.asarray(Image.open(ui.capture(name, cursor=True)).convert("RGB")).astype(int)[694:770, 1294:1370]
    b = np.asarray(Image.open(ui.capture(name + "-bare")).convert("RGB")).astype(int)[694:770, 1294:1370]
    return a[np.abs(a - b).max(2) > 40]


def reddish(p):
    return int(((p[:, 0] > 200) & (p[:, 1] < 110) & (p[:, 2] < 110)).sum())


ui.hold_pointer()
app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-settings", "--pane", "accessibility/display"])
time.sleep(5)
plain = pointer(f"pointer-{MODE}-plain")
ui.check("the pointer is black and white", len(plain) > 40 and reddish(plain) == 0, len(plain))
ui.pointer("move", 850, 600, "wait", 50)
time.sleep(1)
ui.capture(f"pointer-{MODE}-pane")
press("Pointer fill color")
ui.capture(f"pointer-{MODE}-menu")
# Black, White, Graphite, Blue, Purple, Pink, Red
for k in [ui.DOWN] * 6 + [ui.RETURN]:
    ui.key(k)
time.sleep(1)
made = [d for d in os.listdir(ICONS) if d.startswith("ShelfPointer-")]
ui.check("a pointer theme in that colour is made", len(made) == 1, made)
ui.check("KWin's pointer turns red at once", ui.wait_for(lambda: reddish(pointer(f"pointer-{MODE}-red")) > 10, 4))
press("Reset Colors")
ui.check("Reset takes it back", ui.wait_for(lambda: reddish(pointer(f"pointer-{MODE}-reset")) == 0, 4))


def grows():
    time.sleep(1.2)
    ui.pointer(*SHAKE)
    time.sleep(0.2)
    return "shakecursor" in ui.effects_active()


ui.check("shaking works before", grows())
time.sleep(3)
press("Shake mouse pointer to locate")
ui.check("and not when it is switched off", not grows())
press("Shake mouse pointer to locate")
ui.check("and again when it is on", grows())
app.kill()
ui.finish()
