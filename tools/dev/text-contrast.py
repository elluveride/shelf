#!/usr/bin/env python3
"""Can the text on Shelf's glass be read over a white, a black and a busy window? WCAG contrast of the inks (design/tokens.json)
on the glass as KWin really draws it, taken at the worst places of an empty strip beside the text. Limit 4.5:1.
  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_CMD='python3 tools/dev/text-contrast.py light' SHOT_APP_WAIT=200 SHOT_APP_EXITS=1 \
      tools/dev/kwin-shot.sh build OUT light-run-contrast        (and the same with dark)
Not checked: what is meant to be faint, i.e. disabled items and the shortcuts at the right of a menu, which Apple draws alike."""
import json
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1]
KINDS = sys.argv[2:] or ["white", "black", "busy"]
COLOR = json.load(open(f"{ui.HERE}/../../design/tokens.json"))["color"]


def ink(path):
    c = COLOR
    for k in path.split("."):
        c = c[k]
    return np.array(c[MODE]["rgb"], float), c[MODE]["a"]


def lum(rgb):
    c = np.asarray(rgb, float) / 255
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    return c @ np.array([.2126, .7152, .0722])


def worst(path, box, name):
    """the contrast that 98 % of the strip reaches"""
    under = np.asarray(Image.open(path).convert("RGB").crop(box), float).reshape(-1, 3)
    rgb, a = ink(name)
    t, b = lum(under * (1 - a) + rgb * a), lum(under)
    return round(float(np.percentile((np.maximum(t, b) + .05) / (np.minimum(t, b) + .05), 2)), 2)


# surface: how to open it, the empty strip, the inks on it
SURFACES = {
    "menu": (["OpenMenu", "apple"], (110, 206, 188, 266), ["label.primary"]),
    "control center": (["ToggleControlCenter"], (1210, 434, 1400, 448), ["cc.label", "cc.labelSecondary"]),
    "banner": (None, (1260, 76, 1390, 92), ["label.primary", "glassSecondary"]),
}
ui.hold_pointer()
for kind in KINDS:
    page = subprocess.Popen(["/usr/lib/qt6/bin/qml", f"{ui.HERE}/contrast-backdrop.qml", kind], start_new_session=True)
    ui.check(f"{kind} page is up", ui.window("contrast backdrop"))
    time.sleep(1.2)
    for name, (call, box, inks) in SURFACES.items():
        if call:
            ui.shell(*call)
        else:
            subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications",
                            "--method", "org.freedesktop.Notifications.Notify", "Messages", "0", "org.shelf.textedit", "Coach", "Tempo run", "[]", "{}", "0"],
                           check=True, stdout=subprocess.DEVNULL)
        time.sleep(1.3)
        p = ui.capture(f"contrast-{MODE}-{kind}-{name.replace(' ', '-')}")
        for i in inks:
            c = worst(p, box, i)
            ui.check(f"{MODE}, {kind}: {name}, {i}", c >= 4.5, c)
        ui.shell("CloseAll")
        time.sleep(0.6)
    os.killpg(page.pid, 15)
    time.sleep(6 if "banner" in SURFACES else 1)     # the banner goes by itself
ui.finish()
