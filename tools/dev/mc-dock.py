#!/usr/bin/env python3
"""Mission Control on two displays; pointer and click on a window. Each display shows its own Dock once, looking as it does on the desktop (both Docks used to be drawn
on both displays, on top of each other: twice the outline, and a full-width surface more in every frame).
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_CMD='python3 tools/dev/mc-dock.py dark' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-mcdock"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import dbus  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
accel = dbus.Interface(dbus.SessionBus().get_object("org.kde.kglobalaccel", "/component/kwin"), "org.kde.kglobalaccel.Component")
time.sleep(5)
ui.hold_pointer()
desk = Image.open(ui.capture(f"{MODE}-mcdock-desktop")).convert("RGB")
accel.invokeShortcut("Shelf Mission Control")
time.sleep(4)
mc = Image.open(ui.capture(f"{MODE}-mcdock-open")).convert("RGB")
ui.check("Mission Control is open", ImageChops.difference(desk, mc).crop((0, 0, desk.width, 160)).getbbox() is not None)
w = desk.width // 2
for n in (0, 1):
    box = (n * w + w // 4, desk.height - 90, n * w + 3 * w // 4, desk.height)      # the Dock's middle, the outline above it
    a, b = (im.crop(box).convert("L") for im in (desk, mc))
    # brightest line across: the outline, against the Dock's face right under it
    edge = [max(sum(im.crop((0, y, im.width, y + 1)).tobytes()) / im.width for y in range(20)) for im in (a, b)]
    ui.check(f"display {n + 1}: the Dock's outline as on the desktop", edge[0] > 60 and abs(edge[0] - edge[1]) < 12, [round(e) for e in edge])
accel.invokeShortcut("Shelf Mission Control")
time.sleep(1.5)
# a window: the pointer brings the ring and the title, a click chooses it
qml = os.path.join(ui.OUT, "windows.qml")
with open(qml, "w") as f:
    f.write("import QtQuick\nimport QtQuick.Window\nItem { Repeater { model: 2; Item { required property int index; Window { visible: true; width: 500; height: 350; title: 'mc ' + index } } } }")
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml])
time.sleep(3)
place = "let n = 0; for (const x of workspace.windowList()) if (x.caption.startsWith('mc ')) { x.frameGeometry = {x: 80 + 620 * n, y: 200, width: 500, height: 350}; ++n }"
front = lambda: ui.kwin_js("print(workspace.activeWindow ? workspace.activeWindow.caption : '')").splitlines()[-1:]  # noqa: E731
ui.kwin_js(place + " workspace.activeWindow = workspace.windowList().find(x => x.caption === 'mc 0')")
time.sleep(1)
accel.invokeShortcut("Shelf Mission Control")
time.sleep(2)
other = ui.kwin_js("print(workspace.windowList().find(x => x.caption === 'mc 1').x)").splitlines()[-1]
x, y = (1010 if float(other) > 400 else 430), 480
rest = Image.open(ui.capture(f"{MODE}-mcdock-windows")).convert("RGB")
ui.move(x, y)
time.sleep(0.6)
hover = Image.open(ui.capture(f"{MODE}-mcdock-hover")).convert("RGB")
ring = sum(1 for p in hover.crop((0, 160, w, 800)).get_flattened_data() if p[0] < 40 and 110 < p[1] < 150 and p[2] > 240) if hasattr(hover, "get_flattened_data") else 0
ui.check("the pointer brings the ring", ring > 500 and ImageChops.difference(rest, hover).getbbox() is not None, ring)
ui.click(x, y, 1.5)
ui.check("a click chooses the window", front() == ["mc 1"], front())
app.terminate()
ui.finish()
