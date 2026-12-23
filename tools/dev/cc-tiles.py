#!/usr/bin/env python3
"""Clicks every Control Center control in the nested KWin and checks that it did something. Private system bus only (Wi-Fi,
Bluetooth and Sleep would reach the real machine otherwise); locking is only listened for, the harness has no locker.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_CC="$(python3 tools/dev/cc-tiles.py --layout)" SHOT_APP_CMD='python3 tools/dev/cc-tiles.py' SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 \\
      tools/dev/netmock/shots.sh build OUT dark-run-cctiles      reads OUT/run-*.log"""
import json
import os
import subprocess
import sys
import time

SIZES = {"wifi": (2, 1), "bluetooth": (2, 1), "nowplaying": (2, 2), "focus": (2, 1), "display": (4, 1), "sound": (4, 1), "tilewindows": (2, 1)}
AT = {"wifi": (0, 0), "bluetooth": (0, 1), "nowplaying": (2, 0), "focus": (0, 2), "tilewindows": (2, 2), "display": (0, 3), "sound": (0, 4),
      "nightshift": (0, 5), "recording": (1, 5), "darkmode": (2, 5), "hidedock": (3, 5), "missioncontrol": (0, 6), "showdesktop": (1, 6),
      "mute": (2, 6), "screenshot": (3, 6), "lockscreen": (0, 7), "sleep": (1, 7)}
if "--layout" in sys.argv:
    print(json.dumps({"version": 1, "items": [{"id": i, "col": c, "row": r} for i, (c, r) in AT.items()]}))
    sys.exit()

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] == os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"]
CONF = os.path.join(os.environ["XDG_CONFIG_HOME"], "shelf/shell.conf")
W = json.loads(ui.kwin_js("print(JSON.stringify(workspace.activeScreen.geometry.width))"))
CELL, GAP = 64, 12
X0, Y0 = W - 14.5 - 4 * CELL - 3 * GAP, 28 + 15
opened = False


def conf():
    try:
        return open(CONF).read()
    except FileNotFoundError:
        return ""


def cc(want=True):
    global opened
    shown = bool(ui.kwin_js('for (const w of workspace.windowList()) if (!w.deleted && !w.hidden && w.resourceClass.includes("shelf") && w.layer >= 5 && w.frameGeometry.y === 28 && w.frameGeometry.width === ' + str(W) + ' && w.frameGeometry.height > 600) { print("yes"); break }'))
    if shown != want:
        ui.shell("ToggleControlCenter")
        time.sleep(0.9)


def spot(i, dx=0.0):
    c, r = AT[i]
    w, h = SIZES.get(i, (1, 1))
    return X0 + c * (CELL + GAP) + (w * CELL + (w - 1) * GAP) / 2 + dx, Y0 + r * (CELL + GAP) + (h * CELL + (h - 1) * GAP) / 2


def tap(i, dx=0.0, settle=1.0):
    cc()
    ui.click(*spot(i, dx), settle=settle)


def listen(match, *bus):
    p = subprocess.Popen(["dbus-monitor", *bus, match], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    time.sleep(0.5)
    return p


def heard(p, word):
    time.sleep(0.5)
    p.terminate()
    return word in p.communicate()[0]


def differs(a, b, box):
    d = ImageChops.difference(*(Image.open(p).convert("RGB").crop(box) for p in (a, b)))
    return sum(1 for p in d.convert("L").getdata() if p > 24)


time.sleep(6)
ui.hold_pointer()
app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-terminal"], start_new_session=True)
ui.window("org.shelf.terminal", 20)
time.sleep(2)
cc()
before = ui.capture("cc-all")

tap("wifi", -48)
ui.check("wifi: the switch reaches NetworkManager", "radio wifi off" in open(os.environ["NETMOCK_STATE"] + "/nmcli.log").read())
tap("wifi", 30)
shown = ui.capture("cc-wifi-detail")
ui.check("wifi: the label opens the networks", differs(before, shown, (int(X0), Y0 + 160, W - 15, Y0 + 500)) > 3000)
ui.key(ui.ESC)
tap("bluetooth", -48)
ui.check("bluetooth: the switch reaches BlueZ", bool(ui.mock_calls("Set", "org.bluez")), len(ui.mock_calls("Set", "org.bluez")))
tap("focus", -48)
ui.check("focus", "doNotDisturb=true" in conf())
tap("focus", -48)
ui.check("focus again", "doNotDisturb=true" not in conf())
for i, key in (("darkmode", "mode=light"), ("hidedock", "utohide=true")):
    tap(i)
    ui.check(i, key in conf())
    tap(i)
    ui.check(i + " again", key not in conf())
a = ui.capture("cc-mute-0")
tap("mute")
b = ui.capture("cc-mute-1")
x, y = spot("mute")
ui.check("mute: the button lights up", differs(a, b, (int(x - 32), int(y - 32), int(x + 32), int(y + 32))) > 1500)
tap("sound", 60)
c = ui.capture("cc-sound")
x, y = spot("sound")
ui.check("sound: the slider moves", differs(b, c, (int(x - 100), int(y - 32), int(x + 100), int(y + 32))) > 300)
tap("nightshift")
kwinrc = open(os.path.join(os.environ["XDG_CONFIG_HOME"], "kwinrc")).read()
night = subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/org/kde/KWin/NightLight", "--method",
                        "org.freedesktop.DBus.Properties.GetAll", "org.kde.KWin.NightLight"], capture_output=True, text=True).stdout
if "'available': <true>" in night:
    ui.check("nightshift on: constant", "Mode=Constant" in kwinrc and "'enabled': <true>" in night, night[:300])
    tap("nightshift")
    kwinrc = open(os.path.join(os.environ["XDG_CONFIG_HOME"], "kwinrc")).read()
    ui.check("nightshift off again", "Active=true" not in kwinrc)
else:
    ui.check("nightshift: dimmed, writes nothing without a display that can", "Mode=Constant" not in kwinrc, night[:200])

front = ui.window("org.shelf.terminal")
tap("tilewindows", settle=2)
now = ui.window("org.shelf.terminal")
ui.check("tilewindows: the front window goes to one half", now != front and abs(now[2] - W / 2) < 30, (front, now))
tap("missioncontrol", settle=2)
ui.check("missioncontrol", "org.shelf.missioncontrol" in subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Effects", "--method",
         "org.freedesktop.DBus.Properties.Get", "org.kde.kwin.Effects", "activeEffects"], capture_output=True, text=True).stdout)
ui.capture("cc-missioncontrol")
ui.key(ui.ESC, 1.2)
one = ui.capture("cc-desktop-0")
tap("showdesktop", settle=2)
two = ui.capture("cc-desktop-1")
ui.check("showdesktop: the window leaves", differs(one, two, (now[0] + 20, now[1] + 60, now[0] + 300, now[1] + 300)) > 20000)
ui.shell("CloseAll")
tap("showdesktop", settle=2)
for i in ("screenshot", "recording"):
    tap(i, settle=4)
    ui.check(i + ": the Screenshot tools open", ui.window("screenshot", 8))
    ui.capture("cc-" + i)
    ui.key(ui.ESC, 1.5)
    subprocess.run(["pkill", "-f", os.path.dirname(os.environ["XDG_RUNTIME_DIR"]) + "/prefix/bin/shelf-screenshot"])
    time.sleep(1)
m = listen("interface='org.freedesktop.ScreenSaver',member='Lock'", "--session")
tap("lockscreen")
ui.check("lockscreen asks KWin to lock", heard(m, "member=Lock"))
m = listen("interface='org.freedesktop.login1.Manager',member='Suspend'", "--address", os.environ["DBUS_SYSTEM_BUS_ADDRESS"])
tap("sleep")
ui.check("sleep asks logind (the stand-in bus)", heard(m, "member=Suspend"))
os.killpg(app.pid, 15)
ui.finish()
