#!/usr/bin/env python3
"""The menu bar when things don't fit: status items behind the chevron (a switch in Settings, hence
SHOT_SHELLCONF), menus in the >> menu, nothing on top of anything.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_SHELLCONF='[MenuBar]\\nchevron=true' SHOT_W=1024 SHOT_H=700 SHOT_PRE_CMD='python3 shell/tests/fake-statusitem.py --watcher --item A --item B ...' \\
  SHOT_APP_CMD='python3 tools/dev/menubar-overflow.py' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-overflow -- --demo
MENUBAR_APP: a program with long menus to put in front (default: tools/dev/long-menus.qml)."""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

W = int(os.environ.get("SHOT_W", "1024"))
HERE = os.path.dirname(os.path.abspath(__file__))


def spans(path, gap=9):
    """What is drawn in the bar, as [x0, x1] runs of columns that differ from the wallpaper (white ink on dark)."""
    im = Image.open(path).convert("L").crop((0, 5, W, 23))
    px = im.load()
    out = []
    for x in range(W):
        col = [px[x, y] for y in range(18)]
        if max(col) - min(col) > 60:
            if out and x - out[-1][1] <= gap:
                out[-1][1] = x
            else:
                out.append([x, x])
    return out


ui.hold_pointer()
ui.move(W // 2, 400)
a = spans(ui.capture("1-desktop"))
print("desktop", a, flush=True)

app = subprocess.Popen(os.environ.get("MENUBAR_APP", f"/usr/lib/qt6/bin/qml {HERE}/long-menus.qml").split(), env=os.environ | {"QT_QPA_PLATFORMTHEME": "kde"})
time.sleep(5)
b = spans(ui.capture("2-long-menus"))
print("long menus", b, flush=True)
ui.move(W // 2, 400)

def near(x, y):   # the same items; the clock's text may have changed width by a few points in between
    return len(x) == len(y) and all(abs(p - q) <= 6 for s, t in zip(x, y) for p, q in zip(s, t))


left = os.environ.get("MENUBAR_CHEVRON")   # centres measured from the captures: chevron, >> menu
if left:
    chevron, fold = [int(v) for v in left.split(",")]
    ui.click(fold, 14)
    ui.capture("3-fold-menu")
    ui.move(fold + 40, 28 + 5 + 14)
    time.sleep(.6)
    ui.capture("4-fold-submenu")
    ui.click(chevron, 14)
    ui.move(chevron, 14)
    print("open", spans(ui.capture("5-chevron-open")), flush=True)
    ui.move(W // 2, 400, settle=2.6)
    c = spans(ui.capture("6-closed-again"))
    ui.check("the open chevron closes when the pointer has left", near(c, b), c)
app.kill()
ui.finish()
