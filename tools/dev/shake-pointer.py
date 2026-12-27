#!/usr/bin/env python3
"""Shake to locate (KWin's shakecursor with the values of design/tokens.json): shaking makes the pointer larger, and nothing else does.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/shake-pointer.py' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-shake
SHAKE_LOCK_CMD='uv run --with pygame-ce python tools/dev/pointer-lock-game.py' also shakes in a game that locks the pointer."""
import math
import os
import shlex
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

STEP = 8   # ms between two motions


def way(points):
    return sum((["move", round(x), round(y), "wait", STEP] for x, y in points), [])


def strokes(n, width, ms, x=500, y=400, tilt=0.15):
    """n strokes there and back, `ms` each"""
    k, out = max(2, ms // STEP), []
    for s in range(n):
        for i in range(k):
            t = i / k if s % 2 == 0 else 1 - i / k
            out.append((x + width * t, y + width * t * tilt))
    return way(out)


def large(cmd, name=None, after=0.15):
    """does the pointer grow during or right after this? Then waits until it is small again."""
    ui.wait_for(lambda: "shakecursor" not in ui.effects_active(), 5)
    time.sleep(1.1)   # the way so far is forgotten
    ui.pointer(*cmd)
    time.sleep(after)
    r = "shakecursor" in ui.effects_active()
    if name:
        ui.capture(name, cursor=True)
    return r


def height(name, still):
    """of the pointer: what differs from the desktop without one"""
    box = ImageChops.difference(Image.open(f"{ui.OUT}/{name}.png").convert("RGB"), still).convert("L").crop((0, 40, *still.size)).point(lambda v: 255 * (v > 40)).getbbox()   # not the bar: its clock goes on
    return box[3] - box[1] if box else 0


ui.hold_pointer()
time.sleep(5)   # the desktop has to be drawn, or all of it counts as pointer
still = Image.open(ui.capture("shake-still")).convert("RGB")
ui.move(500, 400)
ui.capture("shake-normal", cursor=True)
normal = height("shake-normal", still)
shake = strokes(9, 260, 95)
ui.check("shaking makes the pointer larger", large(shake, "shake-large", 0.3))
big = height("shake-large", still)
ui.check("about four times", 3.3 < big / max(1, normal) < 4.6, f"{normal} -> {big} px")
ui.pointer(*shake)
time.sleep(0.4)
ui.capture("shake-on", cursor=True)
ui.check("shaking on doesn't make it larger still", abs(height("shake-on", still) - big) <= 6, height("shake-on", still))
ui.check("it goes back by itself", ui.wait_for(lambda: "shakecursor" not in ui.effects_active(), 3.5))

ui.check("not by crossing the display quickly", not large(strokes(1, 900, 120, 200)))
ui.check("nor there and back twice in a second", not large(strokes(4, 700, 230, 300)))
circle = [(700 + 200 * math.cos(a), 450 + 200 * math.sin(a)) for a in [i * 2 * math.pi * 1.5 / (1000 / STEP) for i in range(2 * 1000 // STEP)]]
ui.check("nor by circles", not large(way(circle)))
ui.check("nor by a trembling hand", not large(strokes(14, 40, 60)))
ui.check("nor while something is dragged", not large(["down", *shake, "up"]))
if os.environ.get("SHAKE_LOCK_CMD"):
    game = subprocess.Popen(shlex.split(os.environ["SHAKE_LOCK_CMD"]), start_new_session=True)
    ui.check("the game is there", ui.window("Pointer Lock Test", 40) is not None)
    time.sleep(1)
    ui.pointer("move", 600, 400, "wait", 100, "move", 620, 410, "wait", 500)
    ui.check("nor in a game that locks the pointer", not large(shake))
    os.killpg(game.pid, 9)
    ui.wait_for(lambda: ui.window("Pointer Lock Test", 0) is None, 5)
    ui.check("after the game it works again", large(shake))
ui.finish()
