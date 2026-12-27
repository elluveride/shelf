#!/usr/bin/env python3
"""What watching for hung apps costs KWin: the nested KWin's CPU while the pointer moves steadily over an app and keys are typed.
Run it with SHELF_HUNGWATCH=0 (nobody watches) and without, a few times in turns, and compare:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/hungwatch-cost.py' SHOT_APP_WAIT=90 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-cost"""
import glob
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402


def kwin():
    """the KWin of this session's private bus (its environment can't be read: it has capabilities)"""
    return int(subprocess.run(["busctl", "--user", "--json=short", "call", "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                               "GetConnectionUnixProcessID", "s", "org.kde.KWin"], check=True, capture_output=True, text=True).stdout.split("[")[1].split("]")[0])


def cpu(pid):
    """ms of CPU time of all its threads, and how often they were woken"""
    ns = runs = 0
    for f in glob.glob(f"/proc/{pid}/task/*/schedstat"):
        a = open(f).read().split()
        ns, runs = ns + int(a[0]), runs + int(a[2])
    return ns / 1e6, runs


ui.hold_pointer()
time.sleep(6)
app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", "org.shelf.textedit", "--title", "Typed"], stdout=subprocess.DEVNULL)
x, y, w, h = ui.window("Typed")
ui.click(x + w / 2, y + h / 2)
time.sleep(3)
pid = kwin()
on = os.environ.get("SHELF_HUNGWATCH") != "0"


def measure(name, cmd):
    a, t = cpu(pid), time.time()
    ui.pointer(*cmd) if cmd else time.sleep(8)
    b, s = cpu(pid), time.time() - t
    print(f"cost watch={'on' if on else 'off'} {name}: {(b[0] - a[0]) / s:.2f} ms CPU a second, {(b[1] - a[1]) / s:.0f} wakeups a second", flush=True)


STEPS = 5000
way = sum((["move", x + 60 + i % 500 if i % 1000 < 500 else x + 560 - i % 500, y + 200 + i % 3, "wait", 1] for i in range(STEPS)), [])
for _ in range(2):
    measure("still", [])
    measure("moving", way)
    measure("typing", ["key", 30, "wait", 20] * 200)
app.kill()
ui.check("measured", True)
ui.finish()
