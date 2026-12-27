#!/usr/bin/env python3
"""Settings > Wallpaper > Screen Saver with real clicks, in the nested KWin: the switch reaches shell.conf, the full-screen
preview opens, moves and goes at a key and at the pointer.
  UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> SHELF_ASSETS=~/.local/share/shelf/apple-assets SHOT_APP_EXITS=1 SHOT_APP_WAIT=120 \\
    SHOT_APP_CMD='python3 tools/dev/saver-settings.py <OUT>/prefix/bin/shelf-settings light' tools/dev/kwin-shot.sh build <OUT> light-run-saverset"""
import configparser
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops, ImageStat  # noqa: E402

APP, MODE = sys.argv[1:3]
CONF = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"


def enabled():
    c = configparser.ConfigParser(strict=False, interpolation=None)
    c.read(CONF)
    return c.get("ScreenSaver", "enabled", fallback="false") == "true"


def shot(name):
    return Image.open(ui.capture(f"settings-{MODE}-{name}")).convert("RGB")


def differ(a, b):
    return ImageStat.Stat(ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 12 else 0)).mean[0] / 255


ui.hold_pointer()
app = subprocess.Popen([APP, "--pane", "wallpaper/screen-saver"], start_new_session=True)
x, y, w, h = map(int, ui.window("org.shelf.settings", 20))
time.sleep(3)
ui.check("off by default", not enabled())
ui.click(x + w - 48, y + 208)   # the first row's switch
ui.check("the switch turns it on", enabled())
pane = shot("pane")
ui.click(x + w - 56, y + 464)   # Preview
time.sleep(2)
a = shot("preview")
time.sleep(6)
b = shot("preview-later")
ui.check("the preview fills the display", differ(pane, a) > 0.3, round(differ(pane, a), 2))
ui.check("and moves", differ(a, b) > 0.01, round(differ(a, b), 3))
ui.key(57, 1)
ui.check("a key ends it", differ(pane, shot("after-key")) < 0.1)
ui.click(x + w - 56, y + 464)
time.sleep(2)
ui.check("it opens again", differ(pane, shot("preview-again")) > 0.3)
ui.move(500, 300, 1)
ui.check("the pointer ends it", differ(pane, shot("after-pointer")) < 0.1)
ui.click(x + w - 48, y + 208)
ui.check("and off again", not enabled())
os.killpg(app.pid, 15)
ui.finish()
