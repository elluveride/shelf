#!/usr/bin/env python3
"""Control Center's Keyboard Brightness: only there while the keyboard has a light, and its slider reaches logind. The light is a
made-up /sys folder, logind a stand-in on a private system bus that writes into it.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir> SHELF_SYS=<empty folder of your own>
  SHOT_APP_CMD='python3 tools/dev/keylight-tile.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
      tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build OUT dark-run-keylight"""
import asyncio
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
LED = Path(os.environ["SHELF_SYS"]) / "class/leds/tpacpi::kbd_backlight"
MODE = sys.argv[1]
if MODE == "logind":
    sys.path.insert(0, str(HERE / "netmock"))
    from netmock import Mock

    async def set_brightness(msg):
        subsystem, name, level = msg.body
        assert subsystem == "leds" and msg.path == "/org/freedesktop/login1/session/auto"
        (LED.parent / name / "brightness").write_text(f"{level}\n")
        return "", []
    m = Mock("org.freedesktop.login1")
    m.method("org.freedesktop.login1.Session", "SetBrightness", set_brightness)
    asyncio.run(m.run(sys.argv[2]))
    sys.exit()

assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] == os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"] and not os.environ["SHELF_SYS"].startswith("/sys")
sys.path.insert(0, str(HERE))
import uidrive as ui  # noqa: E402
import json  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

ready = Path(os.environ["XDG_RUNTIME_DIR"]) / "logind.ready"
logind = subprocess.Popen([sys.executable, __file__, "logind", str(ready)])
ui.check("the stand-in for logind runs", ui.wait_for(ready.exists, 10))
W = json.loads(ui.kwin_js("print(JSON.stringify(workspace.activeScreen.geometry.width))"))
CELL, GAP = 64, 12
X0, Y0 = W - 14.5 - 4 * CELL - 3 * GAP, 28 + 15
TILE = (X0 + CELL / 2, Y0 + 6 * (CELL + GAP) + CELL / 2)      # the first six rows are full
box = tuple(int(v) for v in (TILE[0] - 32, TILE[1] - 32, TILE[0] + 32, TILE[1] + 32))
level = lambda: int((LED / "brightness").read_text())  # noqa: E731


def shot(name):
    return ui.capture(f"{MODE}-keylight-{name}")


def differs(a, b, where):
    d = ImageChops.difference(*(Image.open(p).convert("RGB").crop(where) for p in (a, b))).convert("L")
    return sum(d.point(lambda v: 255 if v > 24 else 0).histogram()[255:])


time.sleep(4)
ui.hold_pointer()
ui.shell("ToggleControlCenter")
time.sleep(1.5)
none = shot("none")
ui.shell("CloseAll")
LED.mkdir(parents=True)
(LED / "max_brightness").write_text("2\n")
(LED / "brightness").write_text("0\n")
time.sleep(1)
ui.shell("ToggleControlCenter")
time.sleep(1.5)
there = shot("tile")
ui.check("no tile without a light, one with it", differs(none, there, box) > 60, differs(none, there, box))
ui.click(*TILE, settle=1.2)
detail = shot("detail")
ui.check("a click opens the slider", differs(there, detail, (int(X0), Y0, W - 15, Y0 + 90)) > 2000)
x0, y = X0 + 12 + 36, Y0 + 12 + 44          # along the track; its two ends are the symbols
for part, want in ((0.95, 2), (0.5, 1), (0.02, 0), (0.95, 2)):
    ui.click(x0 + part * (4 * CELL + 3 * GAP - 24 - 72), y, 0.5)
    ui.check(f"the slider at {part:.0%}: step {want} of 2", ui.wait_for(lambda: level() == want, 3), level())
full = shot("full")
ui.check("and it shows", differs(detail, full, (int(X0), Y0, W - 15, Y0 + 90)) > 200)
ui.key(ui.ESC, 1)
(LED / "brightness").write_text("0\n")       # the keyboard's own key
ui.shell("CloseAll")
time.sleep(1)
ui.shell("ToggleControlCenter")
time.sleep(1.5)
ui.click(*TILE, settle=1.2)
again = shot("again")
ui.check("what the keyboard's own key did is seen", differs(full, again, (int(X0), Y0, W - 15, Y0 + 90)) > 200)
ui.shell("CloseAll")
for f in LED.iterdir():
    f.unlink()
LED.rmdir()
time.sleep(1)
ui.shell("ToggleControlCenter")
time.sleep(1.5)
gone = shot("gone")
ui.check("the keyboard is unplugged: no tile", differs(none, gone, box) < 20, differs(none, gone, box))
ui.shell("CloseAll")
logind.kill()
ui.finish()
