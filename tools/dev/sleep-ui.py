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
        json.dump({"last": {"time": 1796791458, **k}}, f)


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
last(how="refused", why="something asked the computer to wake up while it was going to sleep")
bus = dbus.bus.BusConnection(ADDRESS)
bus.request_name("org.freedesktop.login1")
m = dbus.lowlevel.SignalMessage("/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep")
m.append(False)
bus.send_message(m)
bus.flush()
time.sleep(5)
ui.capture("sleep-refused")
ui.finish()
sys.exit(bool(ui.failures))
