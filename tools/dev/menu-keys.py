#!/usr/bin/env python3
"""Keyboard access to the menu bar (Ctrl+F2), Option in the Dock's menu, the clock options and Services, with real keys in the
nested KWin:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/menu-keys.py dark' SHOT_APP_WAIT=180 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-menukeys-switcher
("switcher" in the name: only a Shelf session takes Ctrl+F2 off KWin's Switch to Desktop 2)"""
import configparser
import json
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
CTRL, ALT, F2, RIGHT, LEFT, UP, SPACE = 29, 56, 60, 106, 105, 103, 57
CONF = os.path.join(os.environ["XDG_CONFIG_HOME"], "shelf/shell.conf")
W, H = json.loads(ui.kwin_js("const g = workspace.activeScreen.geometry; print(JSON.stringify([g.width, g.height]))"))


def shot(name):
    return ui.capture(f"{MODE}-{name}")


def differs(a, b, box):
    d = ImageChops.difference(*(Image.open(p).convert("RGB").crop(box) for p in (a, b)))
    return sum(1 for p in d.convert("L").getdata() if p > 24)


def chord(*codes, settle=0.6):
    ui.pointer(*[x for c in codes for x in ("keydown", c, "wait", 30)], *[x for c in reversed(codes) for x in ("keyup", c, "wait", 30)])
    time.sleep(settle)


def alive(p):
    return p.poll() is None


DOCKMENU = (440, H - 240, 626, H - 84)
BAR, PANEL = (0, 0, 520, 28), (0, 34, 425, 330)
time.sleep(5)
ui.hold_pointer()
app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-terminal"], start_new_session=True)
ui.window("org.shelf.terminal", 20)
time.sleep(2)
idle = shot("menu-0-idle")
chord(CTRL, F2)
focus = shot("menu-1-focus")
ui.check("Ctrl+F2 selects the first title", differs(idle, focus, BAR) > 100, differs(idle, focus, BAR))
ui.check("...and opens nothing yet", differs(idle, focus, PANEL) < 200, differs(idle, focus, PANEL))
ui.key(RIGHT)
ui.key(RIGHT)
walked = shot("menu-2-right")
ui.check("Right moves on, still closed", differs(focus, walked, BAR) > 100 and differs(idle, walked, PANEL) < 200)
ui.key(ui.DOWN, 0.6)
opened = shot("menu-3-down")
ui.check("Down opens the menu", differs(idle, opened, PANEL) > 3000)
ui.key(RIGHT, 0.6)
ui.check("Right goes to the next open menu", differs(opened, shot("menu-4-next"), PANEL) > 3000)
ui.key(ui.ESC, 0.8)
closed = shot("menu-5-closed")
ui.check("Escape closes it", differs(idle, closed, PANEL) < 200 and differs(idle, closed, BAR) < 100)
chord(CTRL, F2)
chord(CTRL, F2)
ui.check("Ctrl+F2 twice gives the keyboard back", differs(idle, shot("menu-6-back"), BAR) < 100)
ui.check("the app is active again", "org.shelf.terminal" in ui.active_window(), ui.active_window())

# Services: nothing selected, then with text selected
def services(name):
    chord(CTRL, F2)
    ui.key(RIGHT)
    ui.key(ui.DOWN, 0.6)
    ui.type_text("s")   # Settings...
    ui.type_text("s")   # Services
    ui.key(ui.RETURN, 0.8)
    return shot(name)


services("services-1-none")
ui.key(ui.ESC, 0.8)
text = subprocess.Popen(["/usr/lib/qt6/bin/qml", f"{ui.HERE}/text-window.qml"], start_new_session=True)
x, y, w, h = ui.window("Text window", 15)
ui.click(x + w / 2, y + h / 2)
chord(CTRL, 30)   # select all
listed = services("services-2-text")
ui.key(ui.DOWN)
ui.key(ui.RETURN, 1.5)
ui.check("Services > Search in Spotlight opens it with the text", differs(listed, shot("services-3-spotlight"), (W // 4, 100, W * 3 // 4, 330)) > 3000)
ui.key(ui.ESC, 0.8)
services("services-4-again")
for _ in range(3):
    ui.key(ui.DOWN)
ui.key(ui.RETURN, 1.5)
shot("services-5-write")
ui.key(ui.ESC, 0.8)
os.killpg(text.pid, 15)
time.sleep(1)

# Dock menu, Option held
ui.shell("DockMenu", "org.shelf.terminal")
time.sleep(1)
plain = shot("dock-1-plain")
hold = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "keydown", str(ALT), "wait", "2500", "keyup", str(ALT)])
time.sleep(1.4)
option = shot("dock-2-option")
ui.check("Option changes the Dock menu", differs(plain, option, DOCKMENU) > 200, differs(plain, option, DOCKMENU))
hold.wait()
time.sleep(0.6)
back = differs(plain, shot("dock-3-released"), DOCKMENU)
ui.check("...only while held", back < 200, back)   # the text comes back with other antialiasing
ui.check("Terminal still runs", alive(app))
# Force Quit from the keyboard: last item, Option held
ui.key(UP)
shot("dock-4-up")
ui.pointer("keydown", ALT, "wait", 200, "key", ui.RETURN, "wait", 300, "keyup", ALT)
for _ in range(20):
    if not alive(app):
        break
    time.sleep(0.25)
ui.check("Option + Quit force quits (SIGKILL, no save sheet)", app.returncode == -9, app.returncode)


# the clock
def clock(name, **opts):
    c = configparser.ConfigParser(strict=False, interpolation=None)
    c.optionxform = str
    c.read(CONF)
    if not c.has_section("MenuBar"):
        c.add_section("MenuBar")
    for k, v in opts.items():
        c.set("MenuBar", k, str(v).lower())
    with open(CONF, "w") as f:
        c.write(f, space_around_delimiters=False)
    time.sleep(1.2)
    return shot(name)


CLOCK = (W - 260, 0, W, 28)
base = clock("clock-0-default")
for name, opts in (("24h", {"clock24h": True}), ("seconds", {"clockSeconds": True}), ("no-date", {"clockDate": False}), ("no-day", {"clockDay": False})):
    ui.check(f"clock: {name}", differs(base, base := clock(f"clock-{name}", **opts), CLOCK) > 30)
time.sleep(2)
ui.check("the seconds run", differs(base, shot("clock-later"), CLOCK) > 10)

PID = next(int(p) for p in os.listdir("/proc") if p.isdigit() and os.access(f"/proc/{p}/environ", os.R_OK)
           and "shelf-shell" in open(f"/proc/{p}/cmdline").read().split("\0")[0] and os.environ["XDG_RUNTIME_DIR"].encode() in open(f"/proc/{p}/environ", "rb").read())


def wakeups(secs=20):
    left = 60 - time.time() % 60
    if left < secs + 1:
        time.sleep(left + 3)
    def count():
        return sum(int(re.search(r"^voluntary_ctxt_switches:\s+(\d+)", open(f"/proc/{PID}/task/{t}/status").read(), re.M)[1]) for t in os.listdir(f"/proc/{PID}/task"))
    a = count()
    time.sleep(secs)
    return (count() - a) / secs


on = wakeups()
clock("clock-off", clockSeconds=False)
time.sleep(3)
off = wakeups()
ui.check("seconds off: the shell sleeps", off < 1.5, f"{on:.1f}/s with seconds, {off:.1f}/s without")
ui.finish()
