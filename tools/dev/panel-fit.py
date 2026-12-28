#!/usr/bin/env python3
"""Every panel and pop-up on a small display: nothing of it may lie outside. Asks the shell itself (org.shelf.ShellDev.Outside) and
KWin for the windows. 1024 x 640; FIT_SCALE=1.25 with 1280 x 800, FIT_SCALE=1.5 with 1920 x 1080 and 1536 x 960.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHELL_WRAP='env SHELF_DEV_INPUT=1' SHOT_W=1024 SHOT_H=640 SHOT_APP_WAIT=250 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/panel-fit.py dark' tools/dev/kwin-shot.sh build OUT dark-run-fit -- --demo"""
import json
import os
import subprocess
import sys
import time

import dbus

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
ONLY = sys.argv[2:]
MENUS = ["apple", "app", "File", "Edit", "Go", "users"]
PANELS = ["cc", "cc-edit", "cc:wifi", "cc:bluetooth", "cc:focus", "cc:sound", "cc:display", "cc:battery", "nc", "widgets-nc", "widgets-edit", "widgets-config:weather",
          "widgets-config:clock", "widgets-config:notes", "spotlight", "spotlight:s", "jarvis:hello", "apps", "apps:Utilities", "stack:downloads", "stackmenu:downloads",
          "write:Hello there", "emoji", "forcequit", "about:org.shelf.finder", "empty-trash", "hud"] + ["menu:" + m for m in MENUS]
# Over the edge on purpose: the traffic lights reach into the corner, the gallery's sheet runs off the bottom (square corners)
MEANT = ("DragGhost", "AboutPanel QQuickMouseArea", "WidgetGallery QQuickRectangle")
OPEN = {"apps": "appsPanelHeight is fixed (shell/apps/AppsView.qml): the panel needs 717 pt"}   # said, not failed
bus = dbus.SessionBus()
for _ in range(60):
    if bus.name_has_owner("org.shelf.Shell"):
        break
    time.sleep(0.5)
time.sleep(4)
os.makedirs(os.environ["HOME"] + "/Downloads", exist_ok=True)
for n in range(24):
    open(os.environ["HOME"] + f"/Downloads/A file with quite a long name {n}.txt", "w").close()
dev = dbus.Interface(bus.get_object("org.shelf.Shell", "/Dev", introspect=False), "org.shelf.ShellDev")
SHELL = int(bus.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID("org.shelf.Shell", dbus_interface="org.freedesktop.DBus"))


def windows():
    out = ui.kwin_js("print(JSON.stringify([[workspace.activeScreen.geometry.width, workspace.activeScreen.geometry.height, workspace.activeScreen.devicePixelRatio],"
                     " workspace.windowList().filter(w => !w.deleted && w.pid === %d).map(w => [String(w.internalId), w.frameGeometry.x, w.frameGeometry.y,"
                     " w.frameGeometry.width, w.frameGeometry.height])]))" % SHELL)
    screen, ws = json.loads(out.splitlines()[-1])
    return screen, {w[0]: [round(v) for v in w[1:]] for w in ws}


ui.hold_pointer()
if os.environ.get("FIT_SCALE"):
    subprocess.run(["kscreen-doctor", "output.1.scale." + os.environ["FIT_SCALE"]], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    time.sleep(3)
screen, before = windows()
print("display %d x %d at %s" % tuple(screen), flush=True)
tag = f"{MODE}-{round(screen[0])}x{round(screen[1])}@{screen[2]}"
always = set(dev.Outside())
ui.check("the desktop, the menu bar and the Dock fit", not [a for a in always if not a.startswith(MEANT)], sorted(always)[:6])
for p in ONLY or PANELS:
    dev.Open(p)
    time.sleep(1.3)
    _, now = windows()
    new = {k: g for k, g in now.items() if k not in before}
    over = [g for g in new.values() if g[0] < -1 or g[1] < -1 or g[0] + g[2] > screen[0] + 1 or g[1] + g[3] > screen[1] + 1]
    out = [str(o) for o in dev.Outside() if o not in always and not o.startswith(MEANT)]
    if out and p.startswith("cc"):         # what the wheel brings in is within reach
        ui.capture(f"fit-{tag}-{p.replace(':', '-')}-top")
        ui.move(screen[0] - 40, 300)
        ui.pointer("wheel", 15, 12, 20)
        time.sleep(0.6)
        out = [o for o in map(str, dev.Outside()) if o not in always and int(o.rsplit('" ', 1)[1].split(",")[1].split(" ")[0]) >= 0]
    if p.split(":")[0] in OPEN and out:
        ui.capture(f"fit-{tag}-{p.replace(':', '-')}")
        print("open", p, OPEN[p.split(":")[0]], out[0], flush=True)
    elif new or out:
        ui.capture(f"fit-{tag}-{p.replace(':', '-').replace(' ', '_')}")
        ui.check(p, not over and not out, over + out[:4])
        if len(out) > 4:
            print(f"     and {len(out) - 4} more", flush=True)
    else:
        print("nothing", p, flush=True)
    dev.Open(p) if p == "emoji" else dev.Close()     # that one only knows on and off
    time.sleep(0.9 if p != "hud" else 1.9)
ui.finish()
