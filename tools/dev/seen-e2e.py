#!/usr/bin/env python3
"""Does the System widget wake up again? It reads and draws nothing while shelf-glass says that nobody can see it
(shell/backend/seenarea.h, kwin/effects/glass/areawatch.h). Covers it in every way there is and looks after each whether shelf-glass
watches the place where the widget really is, and says the right thing about it: windows, full screen, minimizing, Show Desktop,
another space, Mission Control, screens off, displays that move or go, the effect loaded anew.

  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_WIDGETS='{"version":1,"widgets":[{"kind":"system","size":"small","place":"desktop","col":0,"row":0},{"kind":"clock","size":"small","place":"desktop","col":0,"row":1}]}' \\
  SHELL_WRAP='python3 tools/dev/seen-e2e.py --wrap' SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=400 SHOT_APP_EXITS=1 SHOT_APP_CMD='python3 tools/dev/seen-e2e.py' \\
  tools/dev/kwin-shot.sh build OUT dark-run-seen"""
import atexit
import json
import os
import re
import subprocess
import sys
import threading
import time

import dbus

LOG = os.path.join(os.environ["UIDRIVE_OUT"], "glass.log")
if sys.argv[1:2] == ["--wrap"]:   # the shell with somebody listening from its first word on
    subprocess.Popen(["stdbuf", "-oL", "dbus-monitor", "--session", "interface='org.shelf.Glass'"], stdout=open(LOG, "w"))
    time.sleep(1)
    os.execvpe(sys.argv[2], sys.argv[2:], {**os.environ, "SHELF_DEV_INPUT": "1"})

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

W, H = 1440, 900
bus = dbus.SessionBus()
effects = dbus.Interface(bus.get_object("org.kde.KWin", "/Effects", introspect=False), "org.kde.kwin.Effects")
areas, says = {}, {}   # id -> what is watched, what shelf-glass said last


def listen():
    """WatchArea calls and AreaSeen signals, as they pass on the bus"""
    p = subprocess.Popen(["tail", "-n", "+1", "-F", LOG], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    atexit.register(p.kill)
    member, args = "", []

    def done():
        if member == "WatchArea" and len(args) == 5:
            if args[3] > 0:
                areas[args[0]] = args[1:]
            else:
                areas.pop(args[0], None)
                says.pop(args[0], None)
        elif member == "AreaSeen" and len(args) == 2:
            says[args[0]] = args[1]
    for line in p.stdout:
        if m := re.search(r"member=(\w+)", line):
            member, args = m[1], []
            continue
        if m := re.match(r'\s+(string|double|boolean) "?([^"\n]*)"?', line):
            args.append({"string": str, "double": float, "boolean": lambda v: v == "true"}[m[1]](m[2]))
            if len(args) == {"WatchArea": 5, "AreaSeen": 2}.get(member, 0):
                done()


threading.Thread(target=listen, daemon=True).start()
time.sleep(1)
qml = os.path.join(os.environ["HOME"], "cover.qml")
with open(qml, "w") as f:
    f.write('import QtQuick\nWindow { visible: true; width: 500; height: 400; title: "COVER"; color: "#335577" }\n')


def kscreen(*what):
    subprocess.run(["kscreen-doctor", *what], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20)


def cover(code):
    ui.kwin_js(f"for (const w of workspace.windowList()) if (w.caption === 'COVER') {{ {code} }}")


def shortcut(name):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/component/kwin", "--method",
                    "org.kde.kglobalaccel.Component.invokeShortcut", name], check=True, stdout=subprocess.DEVNULL)


def main_at():
    """origin of the display with the widgets: the one the desktop surface that was asked about first belongs to"""
    out = ui.kwin_js("print(JSON.stringify(workspace.screens.map(s => [s.name, s.geometry.x, s.geometry.y])))")
    return {n: (x, y) for n, x, y in json.loads(out.splitlines()[-1])}


def told(what, seen, wait=6):
    """both widgets, System and Clock"""
    kinds = {"seen": "System", "clock": "Clock"}
    time.sleep(0.8)   # what was true before doesn't count
    end = time.time() + wait
    state = {}
    while time.time() < end:
        state = {kinds[k.split("-")[0]]: v for k, v in list(says.items()) if k in areas and k.split("-")[0] in kinds}
        if state == {"System": seen, "Clock": seen}:
            break
        time.sleep(0.2)
    ui.check(f"{'seen' if seen else 'out of sight'}: {what}", state == {"System": seen, "Clock": seen}, state)


def place():
    return {k.split("-")[0]: v for k, v in list(areas.items())}


def in_the_right_place(what, home):
    """the watched places are where the widgets are: at the same distance from their display's corner as in the beginning"""
    time.sleep(1.5)
    x, y = main_at()[home]
    now = {k: [v[0] - x, v[1] - y] for k, v in place().items()}
    ui.check(f"the right place is watched {what}", now == RIGHT, f"{now}, {home} at {x},{y}, should be {RIGHT}")


ui.hold_pointer()
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml], start_new_session=True)
ui.window("COVER", 20)
cover("w.minimized = true")
time.sleep(2)
ui.check("both widgets are watched", set(place()) == {"seen", "clock"}, place())
HOME = next(n for n, (x, y) in main_at().items() if x <= place()["seen"][0] < x + W)
hx, hy = main_at()[HOME]
RIGHT = {k: [v[0] - hx, v[1] - hy] for k, v in place().items()}
OTHER = next(n for n in main_at() if n != HOME)
print("   widgets on", HOME, RIGHT, flush=True)
told("at the start", True)


def over(name):
    x, y = main_at()[name]
    cover(f"w.noBorder = true; w.minimized = false; w.frameGeometry = {{x: {x + 10}, y: {y + 34}, width: 900, height: 800}}; workspace.activeWindow = w")


over(HOME)
told("a window over them", False)
cover("w.minimized = true")
told("minimized", True)
over(HOME)
told("a window over them again", False)
over(OTHER)
told("the window moved to the other display", True)
over(HOME)
cover("w.fullScreen = true")
told("a full screen window", False)
cover("w.fullScreen = false")
told("full screen left, still covered", False)
cover("w.fullScreen = true")
time.sleep(1)
app.terminate()
told("the full screen window was closed", True)
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml], start_new_session=True)
ui.window("COVER", 20)
time.sleep(0.7)
over(HOME)
told("a window over them", False)
shortcut("Shelf Mission Control")
told("Mission Control", True)
shortcut("Shelf Mission Control")
told("Mission Control closed", False)
ui.kwin_js("workspace.createDesktop(1, 'Two')")
time.sleep(0.5)
ui.kwin_js("workspace.currentDesktop = workspace.desktops[1]")
told("another, empty space", True)
ui.kwin_js("workspace.currentDesktop = workspace.desktops[0]")
told("back in the space with the window", False)
ui.kwin_js("workspace.slotToggleShowDesktop()")
told("Show Desktop", True)
ui.kwin_js("workspace.slotToggleShowDesktop()")
told("Show Desktop left", False)
kscreen("--dpms", "off")
time.sleep(2)
cover("w.minimized = true")
time.sleep(1)
kscreen("--dpms", "on")
told("screens on again, the window minimized meanwhile", True)

# the display with the widgets gets other coordinates
kscreen(f"output.{HOME}.position.0,{H}", f"output.{OTHER}.position.0,0")
in_the_right_place("with the other display above", HOME)
over(HOME)
told("a window over them, displays one above the other", False)
over(OTHER)
told("a window on the other display, at their old place", True)
kscreen(f"output.{OTHER}.disable")
in_the_right_place("alone", HOME)
over(HOME)
told("a window over them, the other display gone", False)
kscreen(f"output.{OTHER}.enable")
kscreen(f"output.{OTHER}.position.0,0", f"output.{HOME}.position.{W},0")
in_the_right_place("with the other display back, to the left", HOME)
cover("w.minimized = true")
told("nothing over them", True)
over(OTHER)
told("a window on the other display", True)

over(HOME)
told("a window over them", False)
effects.unloadEffect("shelf-glass")
time.sleep(0.5)
cover("w.minimized = true")
effects.loadEffect("shelf-glass")
told("the effect loaded anew while they slept (asks once a minute)", True, 75)
app.terminate()
ui.finish()
