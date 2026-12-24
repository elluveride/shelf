#!/usr/bin/env python3
"""The Screenshot toolbar by real clicks: Close, the modes, the selected portion's frame and handles, the timer, the options that
stay. Run like apps-round-e2e.py:
  SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/screenshot-e2e.py" SHOT_APP_EXITS=1 \\
  SHOT_APP_WAIT=200 tools/dev/kwin-shot.sh build <out> dark-run-screenshot"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui

subprocess.run(["bash", str(Path(__file__).parent / "uitree/build.sh"), f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
ENV = os.environ | {"QT_QPA_GENERIC_PLUGINS": "uitree", "QT_PLUGIN_PATH": f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""),
                    "PATH": f"{ui.BUILD}/bin:" + os.environ["PATH"]}


def tree():
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_screenshot", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
    return json.loads(json.loads(r.stdout)["data"][0]) if r.returncode == 0 else []


def item(name):
    return next((c for w in tree() for c in w["controls"] if c["object"] == name), None)


def start():
    p = subprocess.Popen(["shelf-screenshot"], env=ENV, stderr=subprocess.DEVNULL)
    end = time.time() + 10
    while time.time() < end and not item("closeButton"):
        time.sleep(0.2)
    time.sleep(0.6)
    return p


def click(name, settle=0.7):
    c = item(name)
    if not c:
        ui.check(name + " is there", False)
        return
    ui.click(c["x"] + c["width"] / 2, c["y"] + c["height"] / 2, settle)


def stop(p):
    if p.poll() is None:
        p.terminate()
        p.wait(5)
    time.sleep(0.4)


ui.hold_pointer()
time.sleep(3)
p = start()
click("closeButton", 1.5)
ui.check("Close closes it", p.poll() is not None)
stop(p)
for mode in ("modeScreen", "modeWindow", "modePortion", "recordScreen", "recordWindow", "recordPortion"):
    p = start()
    click(mode)
    c = item(mode) or {}
    ui.check(f"{mode} is chosen", "selected=true" in c.get("state", ""), c.get("state"))
    if mode in ("modePortion", "recordPortion"):
        a = item("portionFrame")
        ui.pointer("move", a["x"] + 200, a["y"] + 120, "wait", 80, "down", "wait", 60, "move", a["x"] + 180, a["y"] + 100, "wait", 40, "move", a["x"] + 150, a["y"] + 90, "wait", 60, "up")
        time.sleep(0.4)
        b = item("portionFrame")
        ui.check("the frame moves", (b["x"] - a["x"], b["y"] - a["y"]) == (-50, -30) and b["width"] == a["width"], (a, b))
        for h, dx, dy in (("tl", -1, -1), ("t", 0, -1), ("tr", 1, -1), ("r", 1, 0), ("br", 1, 1), ("b", 0, 1), ("bl", -1, 1), ("l", -1, 0)):
            a, c = item("portionFrame"), item("handle-" + h)
            x, y = c["x"] + c["width"] / 2, c["y"] + c["height"] / 2
            ui.pointer("move", x, y, "wait", 60, "down", "wait", 50, "move", x + 10 * dx, y + 10 * dy, "wait", 40, "move", x + 20 * dx, y + 20 * dy, "wait", 50, "up")
            time.sleep(0.3)
            b = item("portionFrame")
            ui.check(f"handle {h} pulls", abs(b["width"] - a["width"] - 20 * abs(dx)) < 2 and abs(b["height"] - a["height"] - 20 * abs(dy)) < 2, (b["width"] - a["width"], b["height"] - a["height"]))
        ui.capture(mode)
    stop(p)
# the timer and the thumbnail setting: what was chosen last is still chosen the next time, as on macOS
p = start()
click("optionsButton")
ui.capture("options")
click("menuTimer5")
click("optionsButton")
ui.check("5 Seconds has the check mark", "true" in (item("menuTimer5") or {}).get("state", ""), item("menuTimer5"))
click("menuThumbnail")
stop(p)
p = start()
click("optionsButton")
ui.check("kept: 5 Seconds", "true" in (item("menuTimer5") or {}).get("state", ""), item("menuTimer5"))
ui.check("kept: no thumbnail", "true" not in (item("menuThumbnail") or {}).get("state", "true"), item("menuThumbnail"))
click("menuTimerNone")
click("optionsButton")
click("menuThumbnail")
stop(p)
ui.finish()
