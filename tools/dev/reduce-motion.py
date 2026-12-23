#!/usr/bin/env python3
"""Frames of the newest animations (Notification Center, full-screen bar, tile menu, Quick Look), to compare with Reduce
motion on and off: one contact sheet each, and with "reduced" a check that nothing travels.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_SHELLCONF='[Accessibility]\\nreduceMotion=true' SHOT_DESKTOP=1 SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/reduce-motion.py reduced' tools/dev/kwin-shot.sh build OUT light-run-rm -- --demo"""
import glob
import os
import subprocess
import sys
import time

from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

NAME = sys.argv[1]
REDUCED = NAME == "reduced"
DESK = os.path.join(os.path.dirname(os.environ["XDG_CONFIG_HOME"]), "desktop")
FAKE = f"{ui.BUILD}/bin/shelf-fakeinput"


def extent(a, b):
    """Box of what differs clearly between two frames."""
    return ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0).getbbox()


def burst(what, args, crop, duration=0.7):
    prefix = f"{ui.OUT}/rm-{NAME}-{what}"
    for f in glob.glob(prefix + "-*.png"):
        os.unlink(f)
    subprocess.run([sys.executable, f"{ui.HERE}/motion-burst.py", prefix, "--duration", str(duration), "--crop", ",".join(map(str, crop)), *args],
                   check=True, stdout=subprocess.DEVNULL)
    frames = [Image.open(f).convert("RGB") for f in sorted(glob.glob(prefix + "-[0-9]*.png"))]
    end = extent(frames[0], frames[-1])
    ui.check(f"{what}: something opened", end is not None and end[2] - end[0] > 40, end)
    boxes = {b for f in frames[1:-1] if (b := extent(frames[0], f))}
    # a fade keeps its place: no frame reaches outside the final one, or starts far inside it with the full contrast
    moved = [b for b in boxes if end and any(abs(b[i] - end[i]) > 12 for i in range(4))]
    widths[what] = end[2] - end[0] if end else 0
    outside[what] = [b for b in boxes if end and (b[0] < end[0] - 12 or b[1] < end[1] - 12 or b[2] > end[2] + 12 or b[3] > end[3] + 12)]
    print(f"     {len(frames)} frames, {len(boxes)} extents, off the final place: {moved[:4]}")
    return moved


ui.hold_pointer()
moved, outside, widths = {}, {}, {}
shell = "org.shelf.Shell /Shell org.shelf.Shell."
moved["nc"] = burst("nc", ["--call", shell + "ToggleNotificationCenter"], (900, 0, 540, 700))
ui.shell("CloseAll")
time.sleep(1)

app = subprocess.Popen(["/usr/lib/qt6/bin/qml", f"{ui.HERE}/fullscreen-app.qml"], start_new_session=True)
ui.check("full-screen app", ui.window("Full Screen Test"))
time.sleep(1.5)
ui.move(700, 300)
moved["bar"] = burst("bar", ["--cmd", f"{FAKE} move 700 40 wait 30 move 700 0 wait 900"], (0, 0, 1440, 60), 0.9)
os.killpg(app.pid, 15)
time.sleep(1.5)

ql = subprocess.Popen([f"{ui.BUILD}/bin/shelf-quicklook"], start_new_session=True)   # the bus can't start it: no display in its environment
fm = subprocess.Popen([f"{ui.BUILD}/bin/shelf-finder", DESK], start_new_session=True)
x, y, w, h = ui.window("inder")
time.sleep(2)
ui.move(x + w - 80, y + h - 60)
moved["tile"] = burst("tile", ["--cmd", f"{FAKE} move {x + 70} {y + 60} wait 40 move {x + 72} {y + 26} wait 1200"], (x, y, 420, 320), 1.3)
ui.move(x + w - 80, y + h - 60, 1)
ui.pointer("move", x + 356, y + 97, "wait", 200, "click")   # the first icon
time.sleep(0.6)
moved["quicklook"] = burst("quicklook", ["--cmd", f"{FAKE} key 57"], (0, 0, 1440, 900), 1.6)
ui.check("Quick Look is up", ui.window("uicklook", 3) or ui.window("uick Look", 1))
for p in (fm, ql):
    if p.poll() is None:
        os.killpg(p.pid, 15)
if REDUCED:
    ui.check("bar doesn't slide", not moved["bar"], moved["bar"][:3])
    ui.check("nc stays in its place", not outside["nc"], outside["nc"][:3])
    # the soft edges of a faint frame count as less: a zoom starts at the size of an icon
    small = [b for b in moved["quicklook"] if b[2] - b[0] < 0.85 * widths["quicklook"]]
    ui.check("quicklook fades in place", not small, small[:3])
ui.finish()
