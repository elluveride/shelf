#!/usr/bin/env python3
"""org.shelf.windowmotion (windows opening, closing, zooming, going full screen) robustness: whatever happens to a window meanwhile, it
must end up drawn exactly as without the effect, take clicks, and leave nothing behind. The animation is slowed down so that
every case really hits it half way. Run inside the nested KWin of kwin-shot.sh (never on the live desktop):

    tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
    export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
    SHOT_WIDGETS='{"version":1,"widgets":[]}' SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=400 SHOT_APP_EXITS=1 \
    SHOT_APP_CMD='python3 tools/dev/window-motion-stress.py' tools/dev/kwin-shot.sh build SHOT_OUT dark-run-motion
"""
import os
import signal
import subprocess
import sys
import time

import dbus
from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

EFFECT = "org.shelf.windowmotion"
bus = dbus.SessionBus()
effects = dbus.Interface(bus.get_object("org.kde.KWin", "/Effects", introspect=False), "org.kde.kwin.Effects")
props = dbus.Interface(bus.get_object("org.kde.KWin", "/Effects", introspect=False), "org.freedesktop.DBus.Properties")
kwin = bus.get_name_owner("org.kde.KWin")
KWINRC = os.path.join(os.environ["XDG_CONFIG_HOME"], "kwinrc")
SCREEN = 1440


def loaded():
    return [str(e) for e in props.Get("org.kde.kwin.Effects", "loadedEffects")]


def speed(open_ms, fade_ms, close_ms):
    for k, v in (("OpenDuration", open_ms), ("OpenFadeDuration", fade_ms), ("CloseDuration", close_ms), ("ZoomDuration", open_ms),
                 ("ZoomFadeDuration", fade_ms), ("FullScreenInDuration", open_ms), ("FullScreenOutDuration", open_ms)):
        subprocess.run(["kwriteconfig6", "--file", KWINRC, "--group", f"Effect-{EFFECT}", "--key", k, str(v)], check=True)
    effects.reconfigureEffect(EFFECT)
    time.sleep(0.3)


def shot(name):
    return Image.open(ui.capture(name)).convert("RGB")


def differs(a, b):
    d = ImageChops.difference(*(i.crop((0, 40, i.width, i.height - 110)) for i in (a, b))).convert("L").point(lambda v: 255 if v > 12 else 0)
    return d.histogram()[255]


def js(code):
    return ui.kwin_js("const W = workspace.windowList().find(w => w.caption.startsWith('wm-'));\n" + code)


class Window:
    def __init__(self, extra=""):
        q = f"{ui.OUT}/wm.qml"
        with open(q, "w") as f:
            f.write('import QtQuick\nimport QtQuick.Window\nWindow { id: w; property int n: 0; width: 600; height: 400; visible: true; color: "#c040a0"; '
                    f'title: "wm-" + n; {extra} MouseArea {{ anchors.fill: parent; onPressed: ++w.n }} }}\n')
        self.p = subprocess.Popen(["/usr/lib/qt6/bin/qml", q], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(200):
            if js("print(!!W)") == "true":
                return
            time.sleep(0.02)
        raise RuntimeError("no window")

    def end(self, how=signal.SIGTERM):
        self.p.send_signal(how)
        self.p.wait()


def settled(name, clicks=True):
    """the picture is the one without the effect, and the window takes a click where it is"""
    time.sleep(3.2)
    ui.check(f"{name}: KWin lives", bus.get_name_owner("org.kde.KWin") == kwin)
    now = shot(f"wm-{name}")
    effects.unloadEffect(EFFECT)
    time.sleep(0.5)
    n = differs(now, shot(f"wm-{name}-without"))
    effects.loadEffect(EFFECT)
    ui.check(f"{name}: drawn as without the effect", n == 0, n)
    if clicks:
        x, y = map(float, js("print([W.frameGeometry.x + W.frameGeometry.width / 2, W.frameGeometry.y + W.frameGeometry.height / 2].join(' '))").split())
        before = js("print(W.caption)")
        ui.click(int(x), int(y))
        ui.check(f"{name}: takes a click", js("print(W.caption)") != before, before)


ui.hold_pointer()
time.sleep(1)
ui.check("the effect runs, KWin's scale doesn't", EFFECT in loaded() and "scale" not in loaded(), [e for e in loaded() if "scale" in e or "motion" in e])
empty = shot("wm-empty")

w = Window(); settled("opened at the real speed"); w.end(); time.sleep(0.6)
ui.check("closed at the real speed: nothing left", differs(empty, shot("wm-closed")) == 0)

speed(1600, 900, 900)
w = Window(); time.sleep(0.25)
mid = shot("wm-mid")
effects.unloadEffect(EFFECT); time.sleep(0.4)
ui.check("(the slowed animation is really caught half way)", differs(mid, shot("wm-mid-without")) > 1000)
effects.loadEffect(EFFECT)
settled("effect unloaded while opening"); w.end(); time.sleep(1.6)

for name, code in {
        "minimised and back": "W.minimized = true;",
        "moved to the other screen": f"W.frameGeometry = {{x: {SCREEN + 300}, y: 200, width: 600, height: 400}};",
        "across both screens": f"W.frameGeometry = {{x: {SCREEN - 300}, y: 200, width: 600, height: 400}};",
        "full screen": "W.fullScreen = true;",
        "maximised": "W.setMaximize(true, true);",
        "tiny and huge": "W.frameGeometry = {x: 100, y: 100, width: 5000, height: 4000};",
        "another Space and back": "workspace.createDesktop(1, 'x'); W.desktops = [workspace.desktops[1]];"}.items():
    w = Window(); time.sleep(0.2)
    js(code)
    if "back" in name:
        time.sleep(0.4)
        js("W.minimized = false; W.desktops = [workspace.desktops[0]]; workspace.activeWindow = W;")
    settled(name)
    w.end(); time.sleep(1.8)
    ui.check(f"{name}, closed: nothing left", differs(empty, shot("wm-after")) == 0)
spaces_now = ui.kwin_js("print(workspace.desktops.length)")   # one was made above
# (a step, how long until the next one)
for name, steps in {
        "zoomed and back half way": (("W.setMaximize(true, true);", 0.4), ("W.setMaximize(false, false);", 0)),
        "full screen and back half way": (("W.fullScreen = true;", 0.4), ("W.fullScreen = false;", 0)),
        "full screen in the middle of a zoom": (("W.setMaximize(true, true);", 0.4), ("W.fullScreen = true;", 0.3), ("W.fullScreen = false;", 0.3), ("W.setMaximize(false, false);", 0)),
        "zoomed on and off fast": (("W.setMaximize(true, true);", 0.02), ("W.setMaximize(false, false);", 0.02)) * 4,
        "full screen on and off fast": (("W.fullScreen = true;", 0.02), ("W.fullScreen = false;", 0.02)) * 4,
        "moved while zooming": (("W.setMaximize(true, true);", 0.3), ("W.setMaximize(false, false); W.frameGeometry = {x: 80, y: 90, width: 500, height: 300};", 0))}.items():
    w = Window(); time.sleep(2.2)
    for code, wait in steps:
        js(code)
        time.sleep(wait)
    settled(name)
    w.end(); time.sleep(1.8)
    ui.check(f"{name}, closed: nothing left", differs(empty, shot("wm-after")) == 0)
    ui.check(f"{name}: its Space is gone", js("print(workspace.desktops.length)") == spaces_now, js("print(workspace.desktops.length)"))
for code in ("W.setMaximize(true, true);", "W.fullScreen = true;"):
    w = Window(); time.sleep(2.2); js(code); time.sleep(0.4); w.end(signal.SIGKILL); time.sleep(2.2)
    ui.check(f"killed half way through {code[2:].split('(')[0].split(' ')[0]}: nothing left", differs(empty, shot("wm-after")) == 0)

w = Window("visibility: Window.FullScreen;"); settled("opens full screen (a game)"); w.end(); time.sleep(1.8)

for name, how, wait in (("quit while opening", signal.SIGTERM, 0.2), ("killed while opening", signal.SIGKILL, 0.2), ("killed at once", signal.SIGKILL, 0)):
    w = Window(); time.sleep(wait); w.end(how)
    time.sleep(1.8)
    ui.check(f"{name}: nothing left", differs(empty, shot("wm-after")) == 0 and js("print(!W)") == "true")
w = Window(); time.sleep(2); w.end(); time.sleep(0.2)
effects.unloadEffect(EFFECT); time.sleep(0.5)
ui.check("effect unloaded while closing: nothing left", differs(empty, shot("wm-after")) == 0)
effects.loadEffect(EFFECT)

# many windows coming and going at random, some of them killed
ps = []
for i in range(30):
    ps.append(Window.__new__(Window))
    ps[-1].p = subprocess.Popen(["/usr/lib/qt6/bin/qml", f"{ui.OUT}/wm.qml"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.05)
    if i % 3 == 2:
        ps.pop(0).end(signal.SIGKILL if i % 2 else signal.SIGTERM)
for p in ps:
    p.end(signal.SIGKILL)
time.sleep(2.5)
ui.check("30 windows opened and killed: nothing left, KWin lives", differs(empty, shot("wm-after")) == 0 and bus.get_name_owner("org.kde.KWin") == kwin)

# Reduce motion: no time at all
subprocess.run(["kwriteconfig6", "--file", os.path.join(os.environ["XDG_CONFIG_HOME"], "kdeglobals"), "--group", "KDE", "--key", "AnimationDurationFactor", "0"], check=True)
bus.get_object("org.kde.KWin", "/KWin", introspect=False).reconfigure(dbus_interface="org.kde.KWin")
time.sleep(1)
speed(260, 45, 35)
w = Window(); settled("reduced motion"); w.end(); time.sleep(0.8)
ui.check("reduced motion, closed: nothing left", differs(empty, shot("wm-after")) == 0)

# the way back: Shelf's effect off, KWin's on, without a new login
for k, v in (("scaleEnabled", "true"), (f"{EFFECT}Enabled", "false")):
    subprocess.run(["kwriteconfig6", "--file", KWINRC, "--group", "Plugins", "--key", k, v], check=True)
effects.unloadEffect(EFFECT)   # KWin reads [Plugins] at its start only; a running one is told over D-Bus
effects.loadEffect("scale")
time.sleep(0.5)
ui.check("switched back to KWin's effect while it runs", "scale" in loaded() and EFFECT not in loaded(), [e for e in loaded() if "scale" in e or "motion" in e])
w = Window(); time.sleep(1)
ui.check("a window opens with KWin's effect", differs(empty, shot("wm-scale")) > 1000)
w.end(); time.sleep(0.8)
ui.check("and closes: nothing left", differs(empty, shot("wm-after")) == 0)
ui.finish()
