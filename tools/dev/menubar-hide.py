#!/usr/bin/env python3
"""Settings > Menu Bar > Automatically hide and show the menu bar: Always, on two displays, one above the other, with the real
pointer in the nested KWin.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/menubar-hide.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 SHOT_KWIN_ARGS='--output-count 2' \\
      SHELL_WRAP='env SHELF_SESSION=1' tools/dev/kwin-shot.sh build OUT dark-run-barhide"""
import configparser
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
CONF = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
assert not CONF.startswith(os.environ.get("SHELF_REAL_HOME", "/nonexistent") + "/.config"), "nested session only"


def choose(value):   # as Settings writes it; the shell follows the file
    c = configparser.ConfigParser(interpolation=None)
    c.optionxform = str
    c.read(CONF)
    if not c.has_section("MenuBar"):
        c.add_section("MenuBar")
    c.set("MenuBar", "autohide", value)
    with open(CONF + ".new", "w") as f:
        c.write(f, space_around_delimiters=False)
    os.replace(CONF + ".new", CONF)


def bars(top):
    """[usual bar, bar that slid in] on the display that begins at y = top"""
    out = ui.kwin_js('print(JSON.stringify(workspace.windowList().filter(w => !w.deleted && !w.hidden && w.resourceClass.includes("shelf") '
                     '&& w.frameGeometry.width > 1000 && w.frameGeometry.height < 40).map(w => [w.frameGeometry.y, w.layer])))')
    here = [layer for y, layer in json.loads(out or "[]") if abs(y - top) < 2]
    return [any(x < 8 for x in here), any(x >= 8 for x in here)]


def edge(top, wait=0.9):
    ui.pointer("move", 700, top + 40, "wait", 30, "move", 700, top)
    time.sleep(wait)


def maximised():
    """[y, height] once Finder has drawn itself in the new size: KWin asks the app, and answers with the old size until then"""
    ask = lambda do="": json.loads(ui.kwin_js('const w = workspace.windowList().find(w => w.resourceClass.includes("finder") && w.normalWindow); '  # noqa: E731
                                              + do + 'const g = w.frameGeometry; print(JSON.stringify([g.y, g.height]))'))
    now, since, end = ask("w.setMaximize(true, true); "), time.time(), time.time() + 6
    while time.time() < end and time.time() - since < 1:
        time.sleep(0.2)
        last, now = now, ask()
        if now != last:
            since = time.time()
    return now


subprocess.run(["sh", "-c", "kscreen-doctor $(kscreen-doctor -j | python3 -c \"import json,sys; o=json.load(sys.stdin)['outputs']; "
                "print(f'output.{o[0][\\\"name\\\"]}.position.0,0 output.{o[1][\\\"name\\\"]}.position.0,900')\")"], check=True)
time.sleep(3)
ui.hold_pointer()
ui.move(700, 450)
finder = subprocess.Popen([os.path.join(os.environ["UIDRIVE_BUILD"], "bin/shelf-finder")], start_new_session=True)
ui.check("Finder is up", ui.window("home", 20) is not None or "finder" in str(ui.active_window()).lower())
time.sleep(2)

ui.check("by default the bar is there, on both", bars(0) == [True, False] and bars(900) == [True, False], (bars(0), bars(900)))
before = maximised()
ui.check("a maximised window begins under it", before[0] == 28, before)
ui.capture(f"barhide-{MODE}-1-default")

choose("always")
ui.check("Always: it goes from both", ui.wait_for(lambda: bars(0) == [False, False] and bars(900) == [False, False], 6), (bars(0), bars(900)))
time.sleep(1)
after = maximised()
ui.check("the maximised window takes its room", after[0] == 0 and after[1] == before[1] + before[0], (before, after))
ui.capture(f"barhide-{MODE}-2-gone")

edge(0)
ui.check("resting on the top edge brings it, over the window", bars(0) == [False, True], bars(0))
ui.check("only on that display", bars(900) == [False, False], bars(900))
ui.capture(f"barhide-{MODE}-3-revealed")
ui.check("the window stays where it is", maximised() == after, maximised())
ui.move(700, 12, 1.0)
ui.check("it stays under the pointer", bars(0)[1])
ui.move(700, 400, 1.2)
ui.check("it goes when the pointer leaves", not bars(0)[1])

edge(0)
ui.click(24, 12, 0.6)
ui.move(90, 236, 1.2)
ui.check("it stays while a menu is open", bars(0)[1])
ui.capture(f"barhide-{MODE}-4-menu")
ui.key(ui.ESC, 1.2)
ui.check("it goes with the menu", not bars(0)[1])

ui.pointer("move", 700, 850, "wait", 20, "move", 700, 900, "wait", 20, "move", 700, 960)
time.sleep(0.5)
ui.check("going down to the lower display doesn't bring it", bars(900) == [False, False] and not bars(0)[1], (bars(0), bars(900)))
ui.pointer("move", 700, 960, "wait", 20, "move", 700, 903, "wait", 20, "move", 700, 850)
time.sleep(0.5)
ui.check("nor does going up", bars(900) == [False, False] and not bars(0)[1], (bars(0), bars(900)))
edge(900)
ui.check("resting on the lower display's edge brings its own", bars(900) == [False, True] and not bars(0)[1], (bars(0), bars(900)))
ui.move(700, 1300, 1.2)
ui.check("and it goes again", not bars(900)[1])

full = subprocess.Popen(["/usr/lib/qt6/bin/qml", os.path.join(ui.HERE, "fullscreen-app.qml")], start_new_session=True)
ui.check("full-screen app is up", ui.window("Full Screen Test") is not None)
time.sleep(1.5)
top = 900 if ui.kwin_js('print(workspace.windowList().find(w => w.caption === "Full Screen Test").frameGeometry.y)') == "900" else 0
edge(top)
ui.check("over a full-screen app as before", bars(top)[1])
ui.move(700, top + 400, 1.2)
ui.check("gone again", not bars(top)[1])
full.terminate()
full.wait()
time.sleep(1)

choose("fullscreen")
ui.check("In Full Screen Only: back on both", ui.wait_for(lambda: bars(0) == [True, False] and bars(900) == [True, False], 6), (bars(0), bars(900)))
time.sleep(1)
ui.check("the maximised window makes room", maximised() == before, maximised())
edge(0)
ui.check("nothing slides in on the desktop now", not bars(0)[1])
os.killpg(finder.pid, 15)
ui.finish()
