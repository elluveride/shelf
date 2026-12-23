#!/usr/bin/env python3
"""What the Clock widget costs: the shell's wakeups per second with the clock in view, covered by a window, on a display that
is off, and whether the hands are right again afterwards.
  SHOT_WIDGETS='{"version":1,"widgets":[{"kind":"clock","size":"medium","place":"desktop","col":0,"row":0}]}' \\
  SHOT_APP_CMD='python3 tools/dev/clock-idle.py' SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-clock"""
import math
import os
import re
import subprocess
import sys
import time

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

PID = next(int(p) for p in os.listdir("/proc") if p.isdigit() and os.path.exists(f"/proc/{p}/exe")
           and os.access(f"/proc/{p}/environ", os.R_OK) and "shelf-shell" in open(f"/proc/{p}/cmdline").read().split("\0")[0]
           and os.environ["XDG_RUNTIME_DIR"].encode() in open(f"/proc/{p}/environ", "rb").read())


def threads():
    r = {}
    for t in os.listdir(f"/proc/{PID}/task"):
        try:
            r[open(f"/proc/{PID}/task/{t}/comm").read().strip() + t] = int(re.search(r"^voluntary_ctxt_switches:\s+(\d+)", open(f"/proc/{PID}/task/{t}/status").read(), re.M)[1])
        except OSError:
            pass
    return r


def rate(name, secs=20):
    left = 60 - time.time() % 60   # the minute change repaints the digits once: not part of this
    if left < secs + 1:
        time.sleep(left + 3)
    a = threads()
    time.sleep(secs)
    b = threads()
    d = {k: (v - a.get(k, 0)) / secs for k, v in b.items() if v != a.get(k, 0)}
    r = sum(d.values())
    print("    ", {k: round(v, 2) for k, v in sorted(d.items(), key=lambda x: -x[1])[:6]})
    print(f"     {name}: {r:.1f} wakeups/s", flush=True)
    return r


def second_shown(path):
    """The second the red hand points at, from a capture (dial of a medium widget in the first cell)."""
    im = Image.open(path).convert("RGB")
    cx, cy, r = 16 + 16 + 66, 46 + 82, 66
    best = max(range(600), key=lambda i: sum((lambda c: c[0] - max(c[1], c[2]))(im.getpixel((round(cx + math.sin(i * math.pi / 300) * r * k / 20), round(cy - math.cos(i * math.pi / 300) * r * k / 20)))) for k in range(6, 17)))
    return best / 10


def hand(name):
    p = ui.capture(name)
    now = time.time() % 60
    s = second_shown(p)
    d = min((now - s) % 60, (s - now) % 60)
    ui.check(f"{name}: the hand is right", d < 2.2, (round(s, 1), round(now, 1)))


time.sleep(8)
hand("clock-1-in-view")
seen = rate("in view")
page = subprocess.Popen(["/usr/lib/qt6/bin/qml", f"{ui.HERE}/white-window.qml"], start_new_session=True)
ui.check("page is up", ui.window("White page"))
time.sleep(20)
covered = rate("covered")
ui.check("nothing runs while covered", covered < 1.5, round(covered, 1))
os.killpg(page.pid, 15)
time.sleep(1.5)
hand("clock-2-again")
subprocess.run(["kscreen-doctor", "--dpms", "off"], check=False, capture_output=True)
time.sleep(8)
off = rate("display off")
subprocess.run(["kscreen-doctor", "--dpms", "on"], check=False, capture_output=True)
ui.check("nothing runs while the display is off", off < 1.5, round(off, 1))
time.sleep(2)
hand("clock-3-on-again")
ui.check("in view: under 10 wakeups/s", seen < 10, round(seen, 1))
ui.finish()
