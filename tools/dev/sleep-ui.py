#!/usr/bin/env python3
"""Sleep in the nested session: asks first if the computer never came back from the last one, goes at once otherwise, and says
so when a sleep was refused. Private system bus only: Suspend would reach the real computer otherwise.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_CC='{"version":1,"items":[{"id":"sleep","col":0,"row":0}]}' SHOT_APP_CMD='python3 tools/dev/sleep-ui.py' SHOT_APP_WAIT=120 \\
    SHOT_APP_EXITS=1 tools/dev/netmock/shots.sh build OUT dark-run-sleep"""
import json
import os
import subprocess
import sys
import time

import dbus
import dbus.bus
import dbus.lowlevel

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

ADDRESS = os.environ["DBUS_SYSTEM_BUS_ADDRESS"]
assert ADDRESS == os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"] and "/run/dbus/" not in ADDRESS
W = json.loads(ui.kwin_js("print(JSON.stringify(workspace.activeScreen.geometry.width))"))


def last(**k):
    with open(os.environ["NETMOCK_STATE"] + "/sleep.json", "w") as f:
        json.dump({"last": {"time": 1796791458, **k}}, f)   # 8 December


def sleep_tile(name=None, answer=ui.ESC):
    """taps the tile; did logind's stand-in get Suspend?"""
    p = subprocess.Popen(["dbus-monitor", "--address", ADDRESS, "member='Suspend'"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    time.sleep(0.5)
    ui.shell("ToggleControlCenter")
    time.sleep(1)
    ui.click(W - 14.5 - 4 * 64 - 3 * 12 + 32, 28 + 15 + 32, settle=2)
    if name:
        ui.capture(name)
        ui.key(answer, 1)
    p.terminate()
    return "member=Suspend" in p.communicate()[0]


time.sleep(5)
ui.hold_pointer()
last(how="lost", why="something asked the computer to wake up")
ui.check("after a sleep that hung, Sleep asks first", not sleep_tile("sleep-asks"))
ui.check("and its Sleep button does it", sleep_tile("sleep-asks", 28))   # 28: Return
last(how="woke")
ui.check("after a good one it goes to sleep at once", sleep_tile())


def suspends(*actions):
    """how often logind's stand-in gets Suspend within 4 s of these, 0.2 s apart"""
    p = subprocess.Popen(["dbus-monitor", "--address", ADDRESS, "member='Suspend'"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    time.sleep(0.5)
    for a in actions:
        ui.shell("Session", a)
        time.sleep(0.2)
    time.sleep(4)
    p.terminate()
    return p.communicate()[0].count("member=Suspend")


def check_takes(s):
    with open(os.environ["NETMOCK_STATE"] + "/sleep-check-takes", "w") as f:
        f.write(str(s))


check_takes(1)
n = suspends("sleep", "sleep", "sleep")
ui.check("Sleep chosen three times while it still looks: one sleep", n == 1, n)
n = suspends("sleep", "restart")
ui.capture("sleep-then-restart")
ui.check("Sleep, then Restart: no sleep under the dialog", n == 0, n)
ui.key(ui.ESC, 1)
check_takes(60)
n = suspends("sleep")
ui.check("a check that hangs doesn't hold Sleep up", n == 1, n)
check_takes(0)
last(how="refused", why="a device refused to sleep")   # of 8 December
bus = dbus.bus.BusConnection(ADDRESS)
bus.request_name("org.freedesktop.login1")
m = dbus.lowlevel.SignalMessage("/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep")
m.append(False)
bus.send_message(m)
bus.flush()
time.sleep(5)
ui.capture("no-news")
last(time=int(time.time()), how="refused", why="something asked the computer to wake up while it was going to sleep")
bus.send_message(m)
bus.flush()
time.sleep(5)
ui.capture("sleep-refused")
from PIL import Image  # noqa: E402
white = lambda n: sum(min(p) > 185 for p in Image.open(f"{ui.OUT}/{n}.png").convert("RGB").crop((W - 340, 50, W - 20, 115)).get_flattened_data())  # noqa: E731
ui.check("an old refusal is no news", white("no-news") < 20, white("no-news"))
ui.check("a new one is", white("sleep-refused") > 60, white("sleep-refused"))
ui.finish()
sys.exit(bool(ui.failures))
