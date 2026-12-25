#!/usr/bin/env python3
"""The clock is 7 hours behind at login and is put right a moment later, then the other way round: what does the shell show?
The computer's clock isn't touched; the shell and a Jarvis timer get one of their own (tools/dev/clockshim).

  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  python3 tools/dev/clock-jump.py --start       # writes the first offset: it must be there when the shell starts
  SHELL_WRAP="env LD_PRELOAD=$PWD/build/bin/clockshim.so CLOCKSHIM=$UIDRIVE_OUT/offset" SHOT_APP_WAIT=300 SHOT_APP_EXITS=1 \\
  SHOT_SHELLCONF='[Appearance]\\nmode=auto\\n[Focus]\\nscheduleEnabled=true\\nscheduleFrom=18:00\\nscheduleTo=21:30' \\
  SHOT_APP_CMD='python3 tools/dev/clock-jump.py' tools/dev/kwin-shot.sh build OUT run-clock

At first the shell believes it is 13:10 (light, no Focus); the right time is 20:10 (dark, Do Not Disturb by schedule).
"""
import datetime as dt
import os
import struct
import subprocess
import sys
import time
from pathlib import Path

OUT = Path(os.environ["UIDRIVE_OUT"])
FILE, H7 = OUT / "offset", 7 * 3600 * 1000


def to(hour, minute):
    """ms from the computer's clock to that time today"""
    now = dt.datetime.now()
    return round((now.replace(hour=hour, minute=minute, second=5, microsecond=0) - now).total_seconds() * 1000)


def set_offset(ms):
    with open(FILE, "r+b" if FILE.exists() else "w+b") as f:   # in place: the shell has it mapped
        f.write(struct.pack("q", ms))


if "--start" in sys.argv:
    set_offset(to(13, 10))
    sys.exit()

import dbus  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

bus = dbus.SessionBus()
notes = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications", introspect=False), "org.freedesktop.Notifications")
start = struct.unpack("q", FILE.read_bytes())[0]
globals_ = Path(os.environ["XDG_CONFIG_HOME"]) / "kdeglobals"
scheme = lambda: next((x.split("=")[1] for x in (globals_.read_text() if globals_.exists() else "").splitlines() if x.startswith("ColorScheme=")), "")  # noqa: E731


def scheme_within(name, secs):
    t = time.monotonic()
    while time.monotonic() - t < secs:
        if scheme() == name:
            return round(time.monotonic() - t, 1)
        time.sleep(0.1)
    return None


def notify(title):
    notes.Notify("Clock", dbus.UInt32(0), "org.shelf.calculator", title, "came before the jump", dbus.Array([], signature="s"), dbus.Dictionary({}, signature="sv"), 3000)


# Jarvis: a timer that runs across a jump each way rings after its own time, once
timer = """
import asyncio, sys, time
sys.path.insert(0, 'agent')
from shelf_agent.tools import Timers
class X:
    async def notify(self, *a): print('rang', round(time.monotonic() - t0, 1), flush=True)
t0 = time.monotonic()
async def main():
    t = Timers(X()); t.start(12, 'stretch'); await asyncio.sleep(16)
asyncio.run(main())
"""
env = {**os.environ, "LD_PRELOAD": f"{ui.BUILD}/bin/clockshim.so", "CLOCKSHIM": str(FILE), "PYTHONDONTWRITEBYTECODE": "1"}
time.sleep(3)
ui.check("before: light at 13:10", scheme_within("ShelfLight", 15) is not None, scheme())
jarvis = subprocess.Popen([sys.executable, "-c", timer], env=env, stdout=subprocess.PIPE, text=True)
notify("Before the first jump")
time.sleep(3.5)
ui.capture("clock-1-before")
set_offset(start + H7)
took = scheme_within("ShelfDark", 5)
ui.check("7 h forward: dark at 20:10 within 2 s", took is not None and took < 2, took)
notify("Under Do Not Disturb")
time.sleep(1.2)
ui.capture("clock-2-forward")
ui.shell("ToggleNotificationCenter")
time.sleep(1)
ui.capture("clock-3-forward-nc")
ui.shell("CloseAll")
set_offset(start)
took = scheme_within("ShelfLight", 5)
ui.check("7 h back: light again within 2 s", took is not None and took < 2, took)
notify("Banner again")
time.sleep(1.2)
ui.capture("clock-4-back")
ui.shell("ToggleNotificationCenter")
time.sleep(1)
ui.capture("clock-5-back-nc")
ui.shell("CloseAll")
from PIL import Image, ImageChops  # noqa: E402


def corner(name):
    im = Image.open(OUT / f"{name}.png").convert("L")
    return im.crop((im.width - 340, 50, im.width - 20, 95))


# the wallpaper has bright lines there: dark, only a banner's text is brighter than 185; light, compare with the same place before
ui.check("the Focus schedule follows: no banner at 20:10", corner("clock-2-forward").getextrema()[1] < 185, corner("clock-2-forward").getextrema())
moved = sum(v > 25 for v in ImageChops.difference(corner("clock-1-before"), corner("clock-4-back")).get_flattened_data())
ui.check("and a banner again at 13:10", moved > 1000, moved)
rang = jarvis.communicate(timeout=30)[0].split("\n")[:-1]
ui.check("Jarvis' 12 s timer rang once, on time", len(rang) == 1 and 11.5 < float(rang[0].split()[1]) < 13.5, rang)
ui.finish()
sys.exit(bool(ui.failures))
