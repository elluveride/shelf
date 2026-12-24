#!/usr/bin/env python3
"""Can a panel of the shell stay invisible, stay behind or keep the keyboard, and can shelf-glass be brought down with it?
Opens and closes every panel at random, with the screens off, with a monitor unplugged and plugged in meanwhile, with the
Apps pinch let go halfway, with the glass effect unloaded and loaded, and with nonsense sent to the effect.

  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHELL_WRAP='bash tools/dev/jarvis-wrap.sh' SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=900 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/panel-stress.py [section ...]' tools/dev/kwin-shot.sh build OUT dark-run-stress"""
import os
import random
import subprocess
import sys
import time

import dbus
from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

ONLY = sys.argv[1:]
W, H = 1440, 900
bus = dbus.SessionBus()
for _ in range(60):   # the shell starts after Jarvis
    if bus.name_has_owner("org.shelf.Shell"):
        break
    time.sleep(1)
shell = dbus.Interface(bus.get_object("org.shelf.Shell", "/Shell", introspect=False), "org.shelf.Shell")
glass = dbus.Interface(bus.get_object("org.kde.KWin", "/ShelfGlass", introspect=False), "org.shelf.Glass")
effects = dbus.Interface(bus.get_object("org.kde.KWin", "/Effects", introspect=False), "org.kde.kwin.Effects")
random.seed(int(os.environ.get("STRESS_SEED", "1")))
# name, what turns it, the part of the screen where it must show
PANELS = [
    ("spotlight", lambda: shell.ToggleSpotlight(), (460, 200, 980, 600)),
    ("control center", lambda: shell.ToggleControlCenter(), (1100, 30, 1440, 500)),
    ("apps", lambda: shell.ToggleApps(), (400, 150, 1040, 800)),
    ("write", None, (400, 150, 1040, 800)),
    ("menu", None, (0, 30, 320, 400)),
]
is_open = {"menu": False, "write": False}


def pid(name):
    return int(bus.get_name_owner(name) and dbus.Interface(bus.get_object("org.freedesktop.DBus", "/"), "org.freedesktop.DBus")
               .GetConnectionUnixProcessID(name))


KWIN, SHELL = pid("org.kde.KWin"), pid("org.shelf.Shell")


def alive(what):
    try:
        ok = pid("org.kde.KWin") == KWIN and pid("org.shelf.Shell") == SHELL
    except dbus.DBusException as e:
        ok, what = False, f"{what}: {e}"
    ui.check(f"KWin and the shell live after {what}", ok)
    if not ok:
        ui.finish()
        sys.exit(1)


def turn(name, how):
    if how:
        how()
        return
    is_open[name] = not is_open[name]
    if not is_open[name]:
        shell.CloseAll()
    elif name == "menu":
        shell.OpenMenu("apple")
    else:
        shell.WriteWithJarvis("Some words to write again")


def shut():
    shell.CloseAll()
    for k in is_open:
        is_open[k] = False
    time.sleep(0.2)
    ui.key(ui.ESC, 0.1)   # Write with Jarvis isn't one of CloseAll's
    time.sleep(0.9)


def differs(a, b, box):
    a, b = (Image.open(p).convert("L").crop(box) for p in (a, b))
    return sum(ImageChops.difference(a, b).histogram()[12:])


base = None


def shows(name, box, what):
    n = 0
    for _ in range(8):   # a busy machine is late, a stuck panel stays away
        n = differs(ui.capture("now"), base, box)
        if n > 4000:
            break
        time.sleep(0.5)
    ui.check(f"{name} shows {what}", n > 4000, n)


def keyboard_is_back(what):
    # the window below gets what is typed
    before = title()
    ui.key(30)
    for _ in range(10):
        if len(title()) > len(before):
            break
        time.sleep(0.3)
    ui.check(f"keyboard is back {what}", len(title()) > len(before), title()[-30:])


def title():
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('TYPED:')) print(w.caption)").split("\n")[-1]


def each(what, between, may_close=False):
    for name, how, box in PANELS:
        between(name, how)
        if may_close:   # it went with its display: then its key opens it again, at the first press
            time.sleep(1)
            if differs(ui.capture("now"), base, box) <= 4000:
                is_open["menu"] = is_open["write"] = False
                turn(name, how)
        shows(name, box, what)
        shut()
        keyboard_is_back(f"after {name} {what}")
    alive(what)


def toggles():
    def go(name, how):
        for _ in range(2 * random.randint(3, 8) + 1):
            turn(name, how)
            time.sleep(random.choice((0, 0, 0.01, 0.03, 0.06, 0.12, 0.25)))
    for i in range(3):
        each(f"after rapid toggling {i + 1}", go)


def dpms(on):
    subprocess.run(["kscreen-doctor", "--dpms", "on" if on else "off"], check=True, stdout=subprocess.DEVNULL, timeout=20)


def screen_off():
    def go(name, how):
        dpms(False)
        time.sleep(0.6)
        turn(name, how)
        time.sleep(1.2)
        dpms(True)
        time.sleep(0.8)
    each("opened while the screens were off", go)

    def middle(name, how):
        turn(name, how)
        time.sleep(random.choice((0, 0.02, 0.05)))
        dpms(False)
        time.sleep(1)
        dpms(True)
        time.sleep(0.8)
    each("with the screens off in the middle of opening", middle)


def output(on):
    subprocess.run(["kscreen-doctor", "output.2." + ("enable" if on else "disable")], check=True, stdout=subprocess.DEVNULL, timeout=20)


def hotplug():
    def go(name, how):
        turn(name, how)
        output(False)
        time.sleep(random.choice((0, 0.05, 0.3)))
        output(True)
        subprocess.run(["kscreen-doctor", f"output.2.position.{W},0"], stdout=subprocess.DEVNULL, timeout=20)
        time.sleep(1.5)
    each("while the other monitor came and went", go, may_close=True)
    desktop()
    for _ in range(15):
        name, how, _box = random.choice(PANELS)
        turn(name, how)
        output(False)
        time.sleep(random.choice((0, 0.02, 0.1)))
        turn(name, how)
        output(True)
    shut()
    alive("a loose monitor cable")


def desktop():
    # a click on the desktop takes the keyboard, on a display that has just come too; one on the window gives it back
    for x in (700, W + 700):
        ui.click(x, 600)
        ui.check(f"a click on the desktop at {x} takes the keyboard", "shelf-shell" in ui.active_window(), ui.active_window())
        ui.click(200, 740)
        keyboard_is_back(f"after the desktop at {x}")


def effect():
    for i in range(6):
        name, how, _box = PANELS[i % len(PANELS)]
        turn(name, how)
        effects.unloadEffect("shelf-glass")
        time.sleep(random.choice((0, 0.05, 0.3)))
        turn(name, how)
        ui.check("shelf-glass loads again", bool(effects.loadEffect("shelf-glass")))
        effects.reconfigureEffect("shelf-glass")
        time.sleep(0.3)
        shut()
    alive("shelf-glass came and went")
    each("after shelf-glass was loaded again", lambda name, how: turn(name, how))


def pinch():
    dev = dbus.Interface(bus.get_object("org.kde.KWin", "/ShelfDevInput"), "org.shelf.DevInput")
    here = os.path.dirname(os.path.abspath(__file__))
    box = PANELS[2][2]
    assert dev

    def g(*a):
        subprocess.run([sys.executable, f"{here}/gesture.py", *map(str, a)], check=True, stdout=subprocess.DEVNULL)
    for i in range(4):
        g("pinch", 4, 0.75, "--steps", 6, "--hold")          # halfway, and back
        g("pinch-update", 0.98)
        g("pinch-end")
        time.sleep(1.2)
        n = differs(ui.capture("now"), base, box)
        ui.check("a pinch taken back leaves nothing", n < 4000, n)
        keyboard_is_back("after it")
        g("pinch", 4, 0.3, "--steps", random.choice((2, 10)))
        shows("apps", box, "after a whole pinch")
        shell.ToggleApps()                                       # reopened in the middle of closing, by the fingers
        time.sleep(random.choice((0.02, 0.05)))
        g("pinch", 4, 0.3, "--steps", 8)
        shows("apps", box, "pinched open while it closed")
        shut()
        keyboard_is_back("after apps by pinch")
    alive("pinches")


def nonsense():
    nan, inf = float("nan"), float("inf")
    shell.ShowSpotlight("set")
    time.sleep(1)
    odd = [nan, inf, -inf, 1e300, -1e300, 1e9, -1e9, 0.0, 5e-324]
    for scope in ("shelf-spotlight", "shelf-menubar", "shelf-dock", "shelf-"):
        for v in odd:
            for args in ((v, 1, -1, -1), (1, v, -1, -1), (0.5, 0.9, v, 10), (0.5, 0.9, 10, v), (v, v, v, v)):
                glass.SetSurfaceMotion(scope, *map(float, args))
            for tile in (0, 1, 15, 16, -1, 2147483647):
                glass.SetTileOpacity(scope, dbus.Int32(tile), v)
            time.sleep(0.03)
    for v in odd:
        glass.WatchArea("x", v, v, v, v)
    ui.capture("nonsense")
    alive("nonsense on D-Bus")
    for scope in ("shelf-spotlight", "shelf-menubar", "shelf-dock", "shelf-"):
        glass.SetSurfaceMotion(scope, 1.0, 1.0, -1.0, -1.0)
        for tile in range(16):
            glass.SetTileOpacity(scope, tile, 1.0)
    glass.WatchArea("x", 0.0, 0.0, 0.0, 0.0)
    shut()


ui.hold_pointer()
time.sleep(3)
page = os.path.join(os.environ["HOME"], "typed.qml")
with open(page, "w") as f:
    f.write('import QtQuick\nWindow { visible: true; width: 500; height: 160; title: "TYPED:" + t.text\n'
            '    TextEdit { id: t; anchors.fill: parent; focus: true } }\n')
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", page], start_new_session=True)
place = ui.window("TYPED", 20)
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('TYPED:')) { w.frameGeometry = {x: 20, y: 640, width: 400, height: 140}; workspace.activeWindow = w }")
time.sleep(1)
keyboard_is_back("at the start")
base = ui.capture("base")
for f in (desktop, nonsense, toggles, screen_off, hotplug, effect, pinch):
    if not ONLY or f.__name__ in ONLY:
        print("--", f.__name__, flush=True)
        f()
app.kill()
ui.finish()
