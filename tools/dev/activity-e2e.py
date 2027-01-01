#!/usr/bin/env python3
"""Activity Monitor with real pointer and keyboard in a nested session: the five tabs, columns, menus, the alerts, the inspector, CPU Usage,
CPU History, GPU History and the Dock icon. One capture each, at 2x. Quits only the `sleep` it has started itself. Run like apps-round-e2e.py:
  SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/activity-e2e.py [light|dark] [part...]" \\
  SHOT_W=2880 SHOT_H=1800 SHOT_APP_EXITS=1 SHOT_APP_WAIT=400 tools/dev/kwin-shot.sh build <out> light-run-activity"""
import os
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
parts = sys.argv[2:]
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1")
CTRL, ALT, SHIFT, META = 29, 56, 42, 125
RIGHT_BUTTON = "right"
TABS = {"cpu": 429, "memory": 503, "energy": 577, "disk": 651, "network": 724}   # x of the tabs in the 960 pt window
settings = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/activity-monitor.conf"
log = open(f"{ui.OUT}/{mode}-app.log", "w")


def chord(k, *mods, settle=0.6):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "key", k, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(settle)


def shot(name, rect=None, room=0):
    """The whole screen, or a window with `room` points around it"""
    path = ui.capture(f"{mode}-{name}")
    if rect:
        x, y, w, h = (v * 2 for v in rect)
        r = room * 2
        im = Image.open(path)
        im.crop((max(0, x - r), max(0, y - r), min(im.width, x + w + r), min(im.height, y + h + r))).save(path)


def launch(wait=7):
    p = subprocess.Popen(["shelf-activity-monitor"], stderr=log, stdout=log)
    g = ui.window("Activity Monitor", 20)
    ui.check("the window opens", g is not None, g)
    time.sleep(wait)
    return p, [int(v) for v in ui.window("Activity Monitor")]


def stop(p):
    p.terminate()
    p.wait(8)
    time.sleep(0.5)


def tab(g, name, settle=0.8):
    ui.click(g[0] + TABS[name], g[1] + 26, settle)


def tabs():
    p, g = launch(32)   # enough for a graph
    ui.check("the size of macOS's window", g[2:] == [960, 770], g)
    for t in TABS:
        tab(g, t)
        ui.move(g[0] + 200, g[1] + 755)
        shot(t, g)
    stop(p)


def at(title):
    g = ui.window(title, 5)
    return g and [int(v) for v in g]


def head():
    """A click with the right button on the header, a column more, a column less; what is kept after a new start"""
    p, g = launch()
    ui.pointer("move", g[0] + 300, g[1] + 66, "wait", 80, "click", RIGHT_BUTTON)
    time.sleep(1)
    shot("columns-menu", g)
    ui.key(ui.DOWN)
    ui.key(ui.DOWN)                                    # CPU Time
    ui.key(ui.RETURN, 1)
    shot("column-gone", g)
    stop(p)
    ui.check("the columns are in the settings file", "cpu:" in settings.read_text() and "cpuTime:" not in settings.read_text().split("memory=")[0])
    settings.unlink()


def select():
    """Selection, the toolbar's menu, Quit, the inspector, Send Signal"""
    sleeper = subprocess.Popen(["sleep", "600"])
    p, g = launch()
    ui.click(g[0] + 860, g[1] + 26)
    ui.type_text(str(sleeper.pid))
    time.sleep(1)
    ui.click(g[0] + 300, g[1] + 97)
    shot("selected", g)
    ui.click(g[0] + 360, g[1] + 26, 1)
    shot("toolbar-menu", g)
    ui.key(ui.ESC)
    ui.click(g[0] + 311, g[1] + 26, 1.5)
    i = at("sleep (")
    ui.check("the inspector opens", i is not None, i)
    shot("inspector", i, 20)
    for n, x in (("statistics", 0), ("files", 150)):
        ui.click(i[0] + i[2] // 2 + x, i[1] + 130, 1)
        shot("inspector-" + n, i, 20)
    chord(17, CTRL)
    ui.click(g[0] + 300, g[1] + 97)
    ui.click(g[0] + 275, g[1] + 26, 1.5)
    shot("quit", g)
    ui.key(ui.ESC, 1)
    ui.check("Esc quits nothing", sleeper.poll() is None)
    ui.click(g[0] + 275, g[1] + 26, 1.5)
    ui.key(ui.RETURN, 1.5)
    ui.check("Return quits the process", sleeper.poll() == -15, sleeper.poll())
    stop(p)


def monitors():
    """CPU Usage, CPU History and GPU History by keyboard; the grey toolbar of a window behind others"""
    p, g = launch(25)
    for k, title, name in ((3, "CPU Usage", "cpu-usage"), (4, "CPU History", "cpu-history"), (5, "GPU History", "gpu-history")):
        chord(k, CTRL, settle=2)
        w = at(title)
        ui.check(title + " opens", w is not None, w)
        above = ui.kwin_js('for (const w of workspace.windowList()) if (w.caption === "%s") print(w.keepAbove)' % title)
        ui.check(title + " stays above", "true" in above, above)
        shot(name, w, 24)
        if k == 3:
            shot("behind", g)
        chord(17, CTRL, settle=1)
        ui.check(title + " closes with Cmd+W", ui.window(title, 0) is None)
    stop(p)


def sample():
    """View > Sample Process on a process that waits, and the menu of the Dock's tile"""
    sleeper = subprocess.Popen(["sleep", "600"])
    p, g = launch()
    ui.click(g[0] + 860, g[1] + 26)
    ui.type_text(str(sleeper.pid))
    time.sleep(1)
    ui.click(g[0] + 300, g[1] + 97)
    chord(31, CTRL, ALT, settle=6)
    w = at("Sample of sleep")
    ui.check("the sample's window opens", w is not None, w)
    shot("sample", w, 20)
    chord(17, CTRL, settle=1)
    ui.check("it closes with Cmd+W", ui.window("Sample of sleep", 0) is None)
    ui.shell("DockMenu", "org.shelf.activitymonitor")
    time.sleep(1)
    for k in (ui.DOWN, ui.DOWN, 106):                  # the window, Monitors, its first entry
        ui.key(k)
    shot("dock-menu")
    ui.key(ui.RETURN, 2)
    ui.check("Monitors > CPU Usage in the Dock's menu opens it", at("CPU Usage") is not None)
    sleeper.kill()
    stop(p)


def dock():
    """View > Dock Icon: the tile in the Dock"""
    for n, name in enumerate(("app", "cpu-usage", "cpu-history", "network", "disk")):
        settings.parent.mkdir(parents=True, exist_ok=True)
        settings.write_text(f"[View]\ndockIcon={n}\nupdateSeconds=1\n")
        p, g = launch(14)
        im = Image.open(ui.capture(f"{mode}-dock-{name}"))
        im.crop((im.width // 4, im.height - 240, im.width * 3 // 4, im.height)).save(f"{ui.OUT}/{mode}-dock-{name}.png")
        stop(p)
    settings.unlink()


def sizes():
    """Narrow and wide"""
    p, g = launch()
    for w, h in ((660, 500), (1360, 800)):
        ui.kwin_js('for (const w of workspace.windowList()) if (w.caption === "Activity Monitor") w.frameGeometry = {x: 40, y: 40, width: %d, height: %d}' % (w, h))
        time.sleep(1.5)
        shot(f"{w}", at("Activity Monitor"))
    stop(p)


def bar():
    """The menus in Shelf's menu bar"""
    p, g = launch()
    ui.click(g[0] + 300, g[1] + 97)
    shot("menubar")
    for n in range(2, 5):
        ui.shell("OpenMenuAt", n)
        time.sleep(1.2)
        shot(f"menu-{n}")
        ui.shell("CloseAll")
        time.sleep(0.6)
    stop(p)


if __name__ == "__main__":
    subprocess.run(["kscreen-doctor", "output.1.scale.2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    time.sleep(1.5)
    ui.hold_pointer()
    friends = [subprocess.Popen([a], stdout=log, stderr=log) for a in ("shelf-calculator", "shelf-textedit") if parts in ([], ["tabs"])]   # apps with icons
    for part in parts or ["tabs", "head", "select", "monitors", "sample", "dock", "sizes", "bar"]:
        globals()[part]()
    for f in friends:
        f.terminate()
    ui.finish()
