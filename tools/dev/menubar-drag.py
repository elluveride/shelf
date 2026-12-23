#!/usr/bin/env python3
"""Cmd+drag in the menu bar: reorder, take an item off, and what must not move.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_APP_CMD='python3 tools/dev/menubar-drag.py' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-menubardrag -- --demo"""
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

CONF = os.path.join(os.environ["XDG_CONFIG_HOME"], "shelf", "shell.conf")
Y = 12


def conf(key):
    time.sleep(0.3)
    try:
        m = re.search(rf"^{key}=(.*)$", open(CONF).read(), re.M)
    except OSError:
        return []
    return [v.strip().strip('"') for v in m[1].split(",")] if m else []


def drag(x1, x2, y2=Y, cmd=True, shot=None):
    steps = []
    for i in range(1, 13):
        steps += ["move", round(x1 + (x2 - x1) * i / 12), round(Y + (y2 - Y) * i / 12), "wait", 25]
    seq = ["move", x1, Y, "wait", 200] + (["keydown", ui.META, "wait", 150] if cmd else []) + ["down", "wait", 80] + steps + ["wait", 900, "up", "wait", 80]
    seq += ["keyup", ui.META] if cmd else []
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, seq)])
    if shot:
        time.sleep(1.2)
        ui.capture(shot)
    p.wait()
    time.sleep(0.6)


ui.hold_pointer()
before = ui.capture("menubar-0-before")
xs = [int(v) for v in os.environ.get("MENUBAR_X", "").split(",") if v]   # centres: battery, wifi, spotlight, cc, jarvis, clock
battery, wifi, spotlight, cc, jarvis, clock = xs
drag(wifi, battery - 12, shot="menubar-1-moving")
order = conf("order")
ui.check("Wi-Fi moved in front of the battery", order and order.index("wifi") < order.index("battery"), order)
ui.capture("menubar-2-moved")
drag(clock, battery)
ui.check("the clock stays", conf("order") == order, conf("order"))
drag(cc, cc - 40, 300)
ui.check("Control Center can't be taken off", "controlcenter" not in conf("hidden"), conf("hidden"))
drag(jarvis, jarvis - 60, 200, shot="menubar-3-off")
ui.check("Jarvis is off the bar", conf("hidden") == ["jarvis"], conf("hidden"))
ui.capture("menubar-4-removed")
ui.finish()
