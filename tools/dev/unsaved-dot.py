#!/usr/bin/env python3
"""A document with unsaved changes: a dot in the close light, which gives way to the cross under the pointer, and Cmd+D for
"Don't Save" in its alert.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/unsaved-dot.py dark' SHOT_APP_WAIT=90 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-unsaved"""
import os
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
ui.hold_pointer()
time.sleep(4)
app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-textedit"])
x, y, w, h = map(round, ui.window("Untitled", 15))
time.sleep(1.5)


def lights(name):
    """the title bar's left end"""
    ui.capture(f"unsaved-{MODE}-{name}")
    a = np.asarray(Image.open(f"{ui.OUT}/unsaved-{MODE}-{name}.png").convert("RGB")).astype(int)
    return a[y:y + 40, x:x + 90]


def centre(a):
    """of the close light: the leftmost strongly red disc"""
    a = a[:, :30]
    red = (a[..., 0] - a[..., 1] > 90) & (a[..., 0] - a[..., 2] > 90)
    ys, xs = np.nonzero(red)
    return round((ys.min() + ys.max()) / 2), round((xs.min() + xs.max()) / 2)


ui.click(x + w // 2, y + h // 2)
ui.move(x + w // 2, y + h - 40)
time.sleep(0.6)
clean = lights("clean")
cy, cx = centre(clean)
ui.type_text("abc")
time.sleep(1)
edited = lights("edited")
dark = clean[cy, cx].sum() - edited[cy, cx].sum()
ui.check("an edit puts a dot into the close light", dark > 150, f"{clean[cy, cx]} -> {edited[cy, cx]}")
ui.check("and only there", (np.abs(edited[:, cx + 12:] - clean[:, cx + 12:]).max() < 30))
ui.move(x + cx, y + cy)
time.sleep(0.6)
lights("hover")
ui.move(x + w // 2, y + h - 40)
ui.pointer("keydown", 29, "key", 17, "keyup", 29)     # Cmd+W, as keyd sends it
time.sleep(1.2)
ui.capture(f"unsaved-{MODE}-alert")
asked = ui.window("Untitled", 0) is not None
ui.pointer("keydown", 29, "key", 32, "keyup", 29)     # Cmd+D
ui.check("Cmd+D doesn't save and closes", asked and ui.wait_for(lambda: ui.window("Untitled", 0) is None, 5))
app.kill()
ui.finish()
