#!/usr/bin/env python3
"""The shell in a language written from right to left (Hebrew), with real clicks and keys: menu bar, menus, Dock, its stack, banners,
Notification Center. No text cut off without an ellipsis or over another one (uitree's TextTrouble); the captures are for the eye.
  SHELL_WRAP="env LC_ALL= LANG=he_IL.UTF-8 LANGUAGE=he python3 $PWD/tools/dev/long-names.py seed" \\
  SHOT_APP_CMD="python3 $PWD/tools/dev/right-to-left.py" SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build <out> light-run-rtl"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

W, H = (int(v) for v in os.environ.get("RTL_SIZE", "1440x900").split("x"))
LEFT, RIGHT, DOWN = 105, 106, 108
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
conf = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"


def texts():
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_shell", "/UiTree", "org.shelf.UiTree", "TextTrouble"],
                       capture_output=True, text=True)
    return json.loads(json.loads(r.stdout)["data"][0]) if r.returncode == 0 else [r.stderr]


def look(what):
    bad = texts()
    ui.check(f"{what}: every text whole", not bad, bad[:4])
    return ui.capture(what.replace(" ", "-"))


def notify(app, summary, body):
    subprocess.run(["busctl", "--user", "--", "call", "org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications",
                    "Notify", "susssasa{sv}i", app, "0", "", summary, body, "0", "0", "-1"], check=True, stdout=subprocess.DEVNULL)


ui.wait_for(lambda: subprocess.run(["busctl", "--user", "status", "org.freedesktop.Notifications"], capture_output=True).returncode == 0, 60)   # the shell
ui.hold_pointer()
time.sleep(3)
ui.click(W - 20, 12, 0.8)                              # the Apple menu, at the right end
for _ in range(4):
    ui.key(DOWN, 0.1)
look("apple menu")
ui.key(LEFT, 0.5)                                      # into a submenu, or on to the next title, which is to the left
ui.key(LEFT, 0.5)
ui.key(DOWN, 0.2)
look("next menu")
ui.key(ui.ESC)
ui.click(W // 2, 400)
ui.pointer("move", 700, 400, "wait", 80, "click", "right")
time.sleep(0.8)
for _ in range(5):                                     # Sort By, and its submenu with the arrow that points at it
    ui.key(DOWN, 0.1)
ui.key(LEFT, 0.5)
look("desktop menu")
ui.key(RIGHT, 0.3)                                     # back out of it
ui.key(ui.ESC)
notify("Mail", "Practice moved", "Thursday at the lower field")
notify("Mail", "\u05d3\u05d5\u05d7 \u05e1\u05d9\u05db\u05d5\u05dd", "\u05e2\u05d5\u05e0\u05ea \u05d4\u05e8\u05d9\u05e6\u05d4")
time.sleep(1.5)
look("banners")
time.sleep(6)
ui.click(40, 12, 1.5)                                  # the clock, at the left end
look("notification center")
ui.key(ui.ESC, 1)
ui.click(W - 20, 12, 0.5)
ui.key(ui.ESC)

# the Dock from its right end: Finder, Apps, Terminal, TextEdit, ... A drag to the left puts Terminal behind TextEdit
terminal, textedit, y = 907, 849, H - 42
ui.pointer("move", terminal, y, "wait", 300, "down", "wait", 100, "move", terminal - 15, y, "wait", 60, "move", textedit + 10, y, "wait", 60,
           "move", textedit - 4, y, "wait", 400, "up")
time.sleep(1.5)
pins = [l for l in conf.read_text().splitlines() if "terminal" in l and "textedit" in l]
ui.check("dragged to the left, Terminal comes after TextEdit", bool(pins) and pins[0].index("textedit") < pins[0].index("terminal"), pins)
(home / "Downloads").mkdir(exist_ok=True)
for n in ("Results.txt", "Plan.txt", "\u05d3\u05d5\u05d7.txt"):
    (home / "Downloads" / n).write_text("x")
time.sleep(1)
ui.click(475, y, 1.2)                                  # Downloads
look("stack")
ui.key(ui.ESC)
ui.finish()
