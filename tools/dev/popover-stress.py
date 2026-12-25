#!/usr/bin/env python3
"""The popovers that grow out of a tile or a widget (Downloads as a grid, Edit "<Widget>"): on both displays, at 100, 125 and 150 %,
opened again in the middle of closing. An open one is drawn whole and inside its display, glass and all; a closed one leaves
nothing and gives the keyboard back; one widget's note never ends up in another's.

  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_W=1920 SHOT_H=1080 SHELL_WRAP='env SHELF_DEV_INPUT=1' SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=600 SHOT_APP_EXITS=1 \\
  SHOT_SHELLCONF='[Stacks]\\ndownloads\\\\view=grid' \\
  SHOT_WIDGETS='{"version":1,"widgets":[{"kind":"notes","size":"small","place":"desktop","col":0,"row":0,"config":{"text":"first"}},{"kind":"notes","size":"small","place":"desktop","col":0,"row":1,"config":{"text":"second"}}]}' \\
  SHOT_APP_CMD='python3 tools/dev/popover-stress.py' tools/dev/kwin-shot.sh build OUT dark-run-popover"""
import json
import os
import random
import subprocess
import sys
import time
from pathlib import Path

import dbus
from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

bus = dbus.SessionBus()
for _ in range(60):
    if bus.name_has_owner("org.shelf.Shell"):
        break
    time.sleep(1)
shell = dbus.Interface(bus.get_object("org.shelf.Shell", "/Shell", introspect=False), "org.shelf.Shell")
dev = dbus.Interface(bus.get_object("org.shelf.Shell", "/Dev", introspect=False), "org.shelf.ShellDev")
random.seed(int(os.environ.get("STRESS_SEED", "1")))
PX = 1920
down = Path(os.environ["HOME"], "Downloads")
down.mkdir(exist_ok=True)
for i in range(14):
    (down / f"File {i}.txt").write_text(str(i))


def shot(name="now"):
    return Image.open(ui.capture(name)).convert("RGB")


def changed(a, b):
    """the box that differs, without the menu bar (its clock), the typing window and the widgets (they fade with the desktop)"""
    d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 14 else 0)
    d.paste(0, (0, 0, d.width, 50))
    d.paste(0, TYPED)
    d.paste(0, WIDGETS)
    box = d.getbbox()
    return None if box and box[2] - box[0] <= 3 else box   # a text cursor


def title():
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('TYPED:')) print(w.caption)").split("\n")[-1]


def keyboard_is_back(what):
    ui.kwin_js("workspace.activeWindow = workspace.windowList().find(w => w.caption.includes('TYPED:'))")
    before = title()
    ui.key(30)
    end = time.monotonic() + 5
    while title() == before and time.monotonic() < end:
        time.sleep(0.2)
    ui.check(f"{what}: the keyboard is back", title() != before)


def still(limit=8):
    """the picture once nothing moves any more"""
    a, end = shot(), time.monotonic() + limit
    while time.monotonic() < end:
        time.sleep(0.4)
        b = shot()
        if not changed(a, b):
            return b
        a = b
    return a


OPEN = {"grid": lambda: shell.OpenStack("downloads"), "editor": lambda: dev.Open("widgets-config:notes")}
CLOSE = {"grid": lambda: shell.CloseAll(), "editor": lambda: dev.Close()}

ui.hold_pointer()
time.sleep(4)
page = os.path.join(os.environ["HOME"], "typed.qml")
with open(page, "w") as f:
    f.write('import QtQuick\nWindow { visible: true; width: 300; height: 100; title: "TYPED:" + t.text\n    TextEdit { id: t; anchors.fill: parent; focus: true } }\n')
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", page], start_new_session=True)
ui.window("TYPED", 20)

for scale in (1, 1.25, 1.5):
    W, H = PX / scale, 1080 / scale
    # by name: kscreen-doctor's numbers aren't KWin's order
    for what in ([f"output.Virtual-{i}.scale.{scale}" for i in (0, 1)], ["output.Virtual-0.position.0,0", f"output.Virtual-1.position.{round(W)},0"]):
        subprocess.run(["kscreen-doctor", *what], check=True, stdout=subprocess.DEVNULL, timeout=20)
        time.sleep(1)
    time.sleep(3)
    ui.kwin_js("const w = workspace.windowList().find(w => w.caption.includes('TYPED:')); w.frameGeometry = {x: 580, y: 60, width: 300, height: 100}; workspace.activeWindow = w")
    ui.move(int(W / 2), int(H / 2))
    TYPED = tuple(round(v * scale) for v in (540, 40, 940, 240))   # with its shadow
    WIDGETS = (0, 0, round(188 * scale), round(420 * scale))
    for kind, display in (("grid", 0), ("grid", 1), ("editor", 0)):
        what = f"{kind} on display {display + 1} at {scale:.0%}"
        here = lambda: ui.click(round(W * display + W / 2), round(H * 0.45), 0.2)   # noqa: E731  popups open on the display clicked last
        here()
        ui.kwin_js("workspace.activeWindow = workspace.windowList().find(w => w.caption.includes('TYPED:'))")
        base = still()
        here()
        OPEN[kind]()   # once before: the very first drawing of a new popover has coloured edges on its text (Qt, r396 too)
        time.sleep(1)
        CLOSE[kind]()
        time.sleep(0.5)
        here()
        OPEN[kind]()
        time.sleep(1.5)
        whole = still()
        whole.save(f"{ui.OUT}/{kind}-{display + 1}-{scale}.png")
        box = changed(base, whole)
        ui.check(f"{what}: it shows", bool(box) and box[2] - box[0] > 200 * scale and box[3] - box[1] > 150 * scale, box)
        above = (0, 0, 2 * PX, round(1080 - 110 * scale))   # the tile in the Dock lights up on both displays
        box = changed(base.crop(above), whole.crop(above))
        if box:
            left = PX * display
            ui.check(f"{what}: inside its display", box[0] > left and box[2] < left + PX and box[3] <= 1080, box)
        CLOSE[kind]()
        gone = changed(base, still())
        ui.check(f"{what}: closed, nothing is left", not gone, gone)
        keyboard_is_back(what)
        for round_ in range(4):
            here()
            for _ in range(random.randint(2, 7)):
                OPEN[kind]()
                time.sleep(random.choice((0, 0.01, 0.03, 0.08, 0.2)))
                CLOSE[kind]()
                time.sleep(random.choice((0, 0.01, 0.03, 0.06)))   # it takes 85 ms
            if round_ % 2:
                OPEN[kind]()
                time.sleep(1.5)
                d = changed(whole, still())
                ui.check(f"{what}: opened in the middle of closing, it looks the same", not d, d)
                ui.key(ui.ESC, 1)   # it has the keyboard
                if (d := changed(base, still())):
                    ui.check(f"{what}: Escape closes it", False, d)
                    CLOSE[kind]()
        time.sleep(1)
        gone = changed(base, still())
        ui.check(f"{what}: after all that nothing is left", not gone, gone)
        keyboard_is_back(what)

# one note after the other, the second while the first still goes
texts = lambda: [w.get("config", {}).get("text") for w in json.loads(Path(os.environ["XDG_CONFIG_HOME"], "shelf/widgets.json").read_text())["widgets"]]  # noqa: E731
for _ in range(5):
    dev.Open("widgets-config:#1")
    time.sleep(1.2)
    dev.Close()
    dev.Open("widgets-config:#2")
    time.sleep(1.2)
    ui.key(ui.ESC, 1)   # Escape saves
ui.check("each note keeps its own text", texts() == ["first", "second"], texts())
app.kill()
ui.finish()
sys.exit(bool(ui.failures))
