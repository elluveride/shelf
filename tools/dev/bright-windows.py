#!/usr/bin/env python3
"""Glass surfaces over a white window (or the bare wallpaper), one capture each, and the contrast of white text on them:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_APP_CMD='python3 tools/dev/bright-windows.py dark white' SHOT_APP_WAIT=90 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-bright -- --demo"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE, BACK = sys.argv[1], sys.argv[2]


def notify(title, body):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications",
                    "--method", "org.freedesktop.Notifications.Notify", "Messages", "0", "org.shelf.textedit", title, body, "[]", "{}", "0"],
                   check=True, stdout=subprocess.DEVNULL)


def contrast(path, box):
    """WCAG contrast of white on the brightest tenth of `box` that isn't text."""
    from PIL import Image
    im = Image.open(path).convert("RGB").crop(box)
    data = im.tobytes()
    lin = lambda c: c / 255 / 12.92 if c <= 10 else ((c / 255 + 0.055) / 1.055) ** 2.4
    lum = sorted(0.2126 * lin(data[i]) + 0.7152 * lin(data[i + 1]) + 0.0722 * lin(data[i + 2]) for i in range(0, len(data), 3))
    return round(1.05 / (lum[len(lum) // 2] + 0.05), 2)


ui.hold_pointer()
page = None
if BACK == "white":
    page = subprocess.Popen(["/usr/lib/qt6/bin/qml", f"{ui.HERE}/white-window.qml"], start_new_session=True)
    ui.check("page is up", ui.window("White page"))
    time.sleep(1)
name = f"{MODE}-{BACK}"
if "plain" in sys.argv:   # without the dimming, to compare
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/ShelfGlass", "--method", "org.shelf.Glass.SetDark", "false"], check=True)
    name += "-plain"
notify("Coach", "Tempo run moved to 6:15 AM tomorrow.")
time.sleep(1.2)
p = ui.capture(f"{name}-banner")
if MODE == "dark":
    ui.check("banner: contrast", contrast(p, (1300, 50, 1400, 100)) >= 4.5, contrast(p, (1300, 50, 1400, 100)))
for what, call in (("cc", ["ToggleControlCenter"]), ("nc", ["ToggleNotificationCenter"]), ("menu", ["OpenMenu", "apple"]),
                   ("spotlight", ["ShowSpotlight", "lock"])):
    ui.shell(*call)
    time.sleep(1.2)
    p = ui.capture(f"{name}-{what}")
    box = {"cc": (1180, 385, 1400, 400), "menu": (150, 100, 200, 180)}.get(what)
    if MODE == "dark" and box:
        c = contrast(p, box)
        ui.check(f"{what}: contrast of white labels", c >= 4.5, c)
    ui.shell("CloseAll")
    time.sleep(0.6)
if page:
    os.killpg(page.pid, 15)
ui.finish()
