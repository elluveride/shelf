#!/usr/bin/env python3
"""What Shelf does when the computer wakes, without sleeping: logind's signal on the private system bus, KWin's own `awoke` through
org.shelf.DevInput, and the outputs going away and coming back as they do on many graphics cards. Nothing here can put the
real computer to sleep: it refuses any system bus but netmock's.

  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_KWIN_ARGS="--output-count 2" SHOT_APP_CMD='python3 tools/dev/resume-check.py' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
    tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build <dir>/shot dark-run-resume -- --demo
"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

import dbus
import dbus.lowlevel
from PIL import Image, ImageChops, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

ADDR = os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"]
assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] == ADDR and "/run/dbus/" not in ADDR
ses, system = dbus.SessionBus(), dbus.bus.BusConnection(ADDR)
system.request_name("org.freedesktop.login1")
pid = lambda n: int(ses.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID(n, dbus_interface="org.freedesktop.DBus"))  # noqa: E731
kwin = lambda path, i: dbus.Interface(ses.get_object("org.kde.KWin", path), i)  # noqa: E731
before = pid("org.shelf.Shell"), pid("org.kde.KWin")


def sleep_signal(going):
    m = dbus.lowlevel.SignalMessage("/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep")
    m.append(dbus.Boolean(going))
    system.send_message(m)
    system.flush()


def difference(a, b):
    return max(ImageStat.Stat(ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB"))).mean)


ui.shell("ToggleControlCenter")   # glass on screen while it "sleeps"
time.sleep(1.5)
a = ui.capture("resume-before")
glass = kwin("/ShelfGlass", "org.shelf.Glass")
glass.ResetStats()
sleep_signal(True)
time.sleep(0.5)
sleep_signal(False)
kwin("/ShelfDevInput", "org.shelf.DevInput").Wake()
time.sleep(1.5)
st = json.loads(str(glass.Stats()))
ui.check("the glass is blurred anew, not taken from a kept texture", st["reblurs"] > 0, st)
ui.check("the picture is the same", difference(a, ui.capture("resume-after")) < 1.5)
# many wakes in a row, with the glass effect unloaded and loaded in between: its connection goes with it
effects = kwin("/Effects", "org.kde.kwin.Effects")
for i in range(6):
    for _ in range(50):
        kwin("/ShelfDevInput", "org.shelf.DevInput").Wake()
        sleep_signal(False)
    effects.unloadEffect("shelf-glass")
    time.sleep(0.3)
    sleep_signal(False)
    effects.loadEffect("shelf-glass")
    time.sleep(0.5)
time.sleep(2)
ui.check("300 wakes and six reloads of the glass later the picture is the same", difference(a, ui.capture("resume-many")) < 1.5)
ui.shell("CloseAll")
# a monitor that is gone for a moment
for state in ("disable", "enable"):
    subprocess.run(["kscreen-doctor", f"output.2.{state}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2)
sleep_signal(False)
time.sleep(10)   # past the weather's 8 s
bars = ui.kwin_js("let n = 0; for (const w of workspace.windowList()) if (w.resourceName === 'shelf-shell' && w.layer !== undefined && w.frameGeometry.height < 60 && w.frameGeometry.width > 1000) ++n; print(n)")
ui.check("a menu bar on both screens again", bars.splitlines()[-1].strip().endswith("2"), bars)
ui.check("shell and KWin are the same processes", (pid("org.shelf.Shell"), pid("org.kde.KWin")) == before)
ui.shell("ShowSpotlight", "")
time.sleep(1)
ui.check("panels still open", difference(a, ui.capture("resume-spotlight")) > 0)
ui.finish()
sys.exit(bool(ui.failures))
