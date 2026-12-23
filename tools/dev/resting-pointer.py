#!/usr/bin/env python3
"""Cmd+Tab and Spotlight with the mouse lying still over them: the selection must not go to what is under the pointer,
and must follow it once it moves. Real keys (Cmd+Tab, Cmd+Space, typing, arrows) in the nested harness, 1440x900.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>; SHOT_PRE_CMD="python3 $PWD/tools/dev/resting-pointer.py" \\
  SHELL_WRAP="env SHELF_SESSION=1" SHOT_DELAY=90 bash tools/dev/kwin-shot.sh build OUT dark-desktop      reads OUT/pre-*.log
SHELF_SESSION=1: only then does the shell take Cmd+Tab from KWin's own switcher."""
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from uidrive import (BUILD, DOWN, ESC, HERE, META, TAB, active_window, capture, check, finish, key, pointer,  # noqa: E402
                     type_text)

from PIL import Image  # noqa: E402

TAG = os.environ.get("UIDRIVE_TAG", "rest")
SW = json.load(open(f"{HERE}/../../design/tokens.json"))["metrics"]["switcher"]
APPS = ["one", "two", "three"]   # started in this order: Cmd+Tab lists three, two, one, Finder
SPACE = 57


def rest(x, y):
    """Put the pointer somewhere and leave it lying there."""
    pointer("move", x - 40, y - 60, "wait", 60, "move", x, y)
    time.sleep(0.5)


def icon(i, n=len(APPS) + 1):
    width = n * SW["pitch"] + 2 * SW["sidePadding"]
    return (round(720 - width / 2 + SW["sidePadding"] + SW["pitch"] * (i + 0.5)),
            round(450 - SW["height"] / 2 + SW["topPadding"] + SW["selectionSize"] / 2))


def cmd_tab(tabs, name="", during=()):
    """Hold Cmd, press Tab `tabs` times, keep holding (capture `name`), do `during`, let go."""
    seq = ["keydown", META, "wait", 120]
    for _ in range(tabs):
        seq += ["key", TAB, "wait", 220]
    p = subprocess.Popen([f"{BUILD}/bin/shelf-fakeinput", *map(str, [*seq, *during, "wait", 1500, "keyup", META])])
    if name:
        time.sleep(1.0 + 0.25 * tabs)
        capture(f"{TAG}-{name}")
    p.wait()
    time.sleep(0.9)
    return active_window().split("|")[0]


def selected_row(path):
    """Spotlight's highlighted result (0 = first): the row lighter than the panel's edge beside it."""
    im = Image.open(path).convert("L")
    lift = [im.getpixel((955, y)) - im.getpixel((974, y)) for y in range(530, 530 + 64 * 4, 64)]
    return lift.index(max(lift)) if max(lift) >= 6 else None


time.sleep(4)
procs = []
for a in APPS:
    procs.append(subprocess.Popen([f"{BUILD}/bin/shelf-keycatcher", "--app-id", a], stdout=subprocess.DEVNULL))
    time.sleep(1.8)
owner = subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/kglobalaccel",
                        "--method", "org.kde.KGlobalAccel.globalShortcutsByKey", "([285212673],)", "(0,)"],
                       capture_output=True, text=True).stdout
check("Cmd+Tab belongs to Shelf", "shelf-shell" in owner and "'kwin'" not in owner, "" if "shelf-shell" in owner else owner)
rest(300, 700)
check("three is in front", active_window().startswith("three"), active_window())

order = list(reversed(APPS))     # most recent first
for under in (0, 2, 3):
    rest(*icon(under))
    got = cmd_tab(1, f"switch-under{under}")
    check(f"Cmd+Tab, pointer resting on icon {under}: the previous app", got == order[1], got)
    order.insert(0, order.pop(1))
rest(*icon(0))
got = cmd_tab(2, "switch-twice")
check("Cmd+Tab+Tab, pointer on icon 0: the app before that", got == order[2], got)
order.insert(0, order.pop(2))
rest(*icon(0))
x, y = icon(2)
got = cmd_tab(1, "", during=["move", x - 8, y, "wait", 60, "move", x, y, "wait", 200])
check("moving the pointer selects", got == order[2], got)
order.insert(0, order.pop(2))
rest(*icon(2))
quick = subprocess.run([f"{BUILD}/bin/shelf-fakeinput", *map(str, ["keydown", META, "wait", 40, "key", TAB, "wait", 40, "keyup", META])])
time.sleep(0.9)
got = active_window().split("|")[0]
check("quick tap over a resting pointer", got == order[1], got)


# Spotlight: pointer lying where the results will be
def spotlight(pos, text, name, *keys):
    rest(*pos)
    pointer("keydown", META, "key", SPACE, "keyup", META)
    time.sleep(0.9)
    shots = []
    for i, c in enumerate(text):
        type_text(c)
        time.sleep(0.5)
        shots.append(capture(f"{TAG}-spot-{name}-{i}"))
    for i, k in enumerate(keys):
        key(k, 0.4)
        shots.append(capture(f"{TAG}-spot-{name}-key{i}"))
    key(ESC)
    key(ESC)
    time.sleep(0.6)
    return shots


rows = [selected_row(p) for p in spotlight((720, 660), "cal", "row2", DOWN)]
check("Spotlight, pointer resting on row 3: typing keeps the first, Down goes to the second", rows == [0, 0, 0, 1], rows)
rows = [selected_row(p) for p in spotlight((720, 595), "sys", "row1", DOWN, DOWN)]
check("Spotlight, pointer resting on row 2: same, and Down again goes to the third", rows == [0, 0, 0, 1, 2], rows)
rest(720, 595)
pointer("keydown", META, "key", SPACE, "keyup", META)
time.sleep(0.9)
type_text("cal")
time.sleep(0.5)
pointer("move", 722, 597, "wait", 30, "move", 724, 600)   # the first event only tells where the pointer was
time.sleep(0.4)
row = selected_row(capture(f"{TAG}-spot-moved"))
check("moving the pointer selects its row", row == 1, row)
key(ESC)
key(ESC)
for p in procs:
    p.terminate()
finish()
