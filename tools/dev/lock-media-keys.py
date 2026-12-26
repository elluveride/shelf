#!/usr/bin/env python3
"""The player keys while the screen is really locked (nested KWin, stand-in greeter, no password):
  FAKE_GREETER_SECS=14 UNLOCK_SCRIPT=lock-media-keys.py UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> tools/dev/unlock-anim.sh <out>"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402


def saver(method):
    return subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.ScreenSaver", "--object-path", "/ScreenSaver", "--method",
                           "org.freedesktop.ScreenSaver." + method], capture_output=True, text=True, timeout=10).stdout


for _ in range(60):   # KWin may lock a fresh session by itself; the stand-in opens it again
    time.sleep(0.5)
    if "false" in saver("GetActive"):
        break
time.sleep(5)
ui.hold_pointer()
log = open(ui.OUT + "/lock-media.calls", "w+")
player = subprocess.Popen(["python3", f"{ui.HERE}/../../shell/tests/fake-mpris.py", "--name", "lock"], stdin=subprocess.PIPE, stdout=log, text=True)
time.sleep(1.5)
ui.key(163, 1)
calls = lambda: [c.split()[1] for c in open(log.name) if c.startswith("CALL")]  # noqa: E731
ui.check("unlocked: next", calls() == ["Next"], calls())
saver("Lock")
time.sleep(4)
ui.check("the screen is locked", "true" in saver("GetActive"))
for key in (164, 163, 165):
    ui.key(key, 0.8)
ui.check("locked: play/pause, next, previous reach the player once each", calls()[1:] == ["PlayPause", "Next", "Previous"], calls()[1:])
ui.check("still locked", "true" in saver("GetActive"))
player.kill()
ui.finish()
