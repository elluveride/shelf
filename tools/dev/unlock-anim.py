#!/usr/bin/env python3
"""Runs inside tools/dev/unlock-anim.sh: locks the nested KWin, waits for the stand-in greeter to unlock it, and checks that the
desktop settles in and is usable at once."""
import glob
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops, ImageStat  # noqa: E402

MODE = sys.argv[1]
REDUCED = "reduced" in sys.argv
TAG = f"{MODE}-unlock{'-reduced' if REDUCED else ''}"
RUNTIME = os.environ["XDG_RUNTIME_DIR"]
assert "/run/dbus/" not in os.environ["DBUS_SYSTEM_BUS_ADDRESS"]


def saver(method):
    return subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.ScreenSaver", "--object-path", "/ScreenSaver", "--method",
                           "org.freedesktop.ScreenSaver." + method], capture_output=True, text=True, timeout=10).stdout


def differ(a, b, box=None):
    d = ImageChops.difference(a.crop(box) if box else a, b.crop(box) if box else b).convert("L").point(lambda v: 255 if v > 24 else 0)
    return ImageStat.Stat(d).sum[0] / 255


def burst(what, *args):
    prefix = f"{ui.OUT}/{TAG}-{what}"
    for f in glob.glob(prefix + "-*.png"):
        os.unlink(f)
    r = subprocess.run([sys.executable, f"{ui.HERE}/motion-burst.py", prefix, *args], capture_output=True, text=True)
    print(r.stdout[-1500:], r.stderr[-600:])
    return [Image.open(f).convert("RGB") for f in sorted(glob.glob(prefix + "-[0-9]*.png"))]


for _ in range(60):   # KWin may lock a fresh session by itself; the stand-in opens it again
    time.sleep(0.5)
    if "false" in saver("GetActive"):
        break
time.sleep(5)
ui.hold_pointer()
term = subprocess.Popen([f"{ui.BUILD}/bin/shelf-terminal"], start_new_session=True)
x, y, w, h = map(int, ui.window("org.shelf.terminal", 20))
time.sleep(2)
rest = Image.open(ui.capture(f"{TAG}-0-rest")).convert("RGB")
frames = burst("play", "--call", "org.kde.KWin /ShelfDevInput org.shelf.DevInput.PlayUnlock", "--duration", "1.2")
bar = (0, 0, rest.width, 28)
ui.check("the first frame is not the desktop at rest", differ(rest, frames[0]) > 5000, int(differ(rest, frames[0])))
black = [i for i, f in enumerate(frames) for x, y in ((0, 450), (1, 450), (900, 0), (900, 1), (rest.width - 1, 450), (900, rest.height - 1))
         if max(f.getpixel((x, y))) < 8 <= max(rest.getpixel((x, y)))]
ui.check("no black edge while the wallpaper is enlarged", not black, black)
ui.check("the last one is", differ(rest, frames[-1]) < 400, int(differ(rest, frames[-1])))
ui.check("menu bar text fades in", differ(rest, frames[0], bar) > 200, int(differ(rest, frames[0], bar)))

before = open(f"{RUNTIME}/greeter.log").read().count("greeter") if os.path.exists(f"{RUNTIME}/greeter.log") else 0
saver("Lock")
time.sleep(1.5)
ui.check("locked", "true" in saver("GetActive"))
ui.check("the stand-in greeter ran", open(f"{RUNTIME}/greeter.log").read().count("greeter") > before)
end = time.time() + 15
while "true" in saver("GetActive") and time.time() < end:
    time.sleep(0.01)
first = Image.open(ui.capture(f"{TAG}-1-first")).convert("RGB")
ui.check("unlocked", "false" in saver("GetActive"))
print("     changed pixels in the first capture after unlocking:", int(differ(rest, first)))
ui.type_text("echo open")   # the keyboard is back at once
time.sleep(1.2)
done = Image.open(ui.capture(f"{TAG}-2-done")).convert("RGB")
ui.check("the desktop is in place", differ(rest, done, (0, 0, rest.width, 240)) < 400, int(differ(rest, done, (0, 0, rest.width, 240))))
ui.check("typing reached the terminal", differ(rest, done, (x, y + 170, x + w, y + h)) > 50)
os.killpg(term.pid, 15)
ui.finish()
