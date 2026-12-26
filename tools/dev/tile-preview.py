#!/usr/bin/env python3
"""The pane that shows where a window dragged to a screen edge will land (kwin/outline/outline.qml): is what lies behind it
blurred by shelf-glass, inside the pane only, and is it all gone after the drop? A striped window lies behind.

  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_CMD='python3 tools/dev/tile-preview.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
    tools/dev/kwin-shot.sh build SHOT_OUT dark-run-tile       (light-run-tile with 'light')"""
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
q = f"{ui.OUT}/tile.qml"
with open(q, "w") as f:
    f.write('''import QtQuick
import QtQuick.Window
QtObject {
    property Window back: Window { x: 40; y: 60; width: 660; height: 700; visible: true; title: "stripes"
        Row { Repeater { model: 33; Rectangle { required property int index; width: 20; height: 700; color: index % 2 ? "white" : "#103090" } } } }
    property Window front: Window { x: 860; y: 300; width: 400; height: 300; visible: true; title: "dragged"; color: "#c06030" }
}''')
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", q])
ui.hold_pointer()
ui.window("dragged", 20)
time.sleep(1)
ui.kwin_js("const by = n => workspace.windowList().find(w => w.caption.startsWith(n));"
           "by('stripes').frameGeometry = {x: 40, y: 60, width: 660, height: 740}; by('dragged').frameGeometry = {x: 860, y: 300, width: 400, height: 330}; workspace.activeWindow = by('dragged')")
time.sleep(0.6)


def pixels(name):
    return np.asarray(Image.open(ui.capture(name)).convert("RGB")).astype(float)


before = pixels(f"tile-before-{mode}")
steps = [v for i in range(1, 31) for v in ("move", 1060 - 1060 * i / 30, 312 + 60 * i / 30, "wait", 12)]
hold = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, ["move", 1060, 312, "wait", 80, "down", "wait", 80, *steps, "wait", 2500, "move", 700, 400, "wait", 100, "up"])])
time.sleep(2.0)
held = pixels(f"tile-held-{mode}")
hold.wait()
time.sleep(1.0)
row = slice(640, 700)                                  # below the dragged window


def contrast(a, x0, x1):
    return float(a[row, x0:x1].mean((0, 2)).std())


ui.check("behind the pane the stripes are blurred", contrast(held, 120, 600) < 0.5 * contrast(before, 120, 600), f"{contrast(before, 120, 600):.0f} -> {contrast(held, 120, 600):.0f} levels")
ui.check("the desktop beside the pane is untouched", np.abs(held[640:700, 730:850] - before[640:700, 730:850]).mean() < 1)
corner = np.abs(held[720:800, 0:5] - before[720:800, 0:5]).mean()   # below the dragged window
ui.check("no glass in the gap round the pane", corner < 2, f"{corner:.1f}")
ui.kwin_js("const by = n => workspace.windowList().find(w => w.caption.startsWith(n)); by('dragged').setMaximize(false, false); by('dragged').frameGeometry = {x: 860, y: 300, width: 400, height: 330}; workspace.activeWindow = by('dragged')")
time.sleep(1)
after = pixels(f"tile-after-{mode}")
ui.check("nothing left after the drop", np.abs(after[60:800, 0:850] - before[60:800, 0:850]).mean() < 1, f"{np.abs(after[60:800, 0:850] - before[60:800, 0:850]).mean():.2f}")
app.kill()
ui.finish()
