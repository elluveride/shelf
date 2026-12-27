#!/usr/bin/env python3
"""Scroll bars, menus, window shortcuts and inactive windows, with real pointer, wheel, touchpad and keys in the nested KWin:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> SHELF_POINTING=touchpad
  SHOT_APP_CMD='python3 tools/dev/controls-e2e.py light windows menus scroll inactive' SHOT_APP_WAIT=500 SHOT_APP_EXITS=1 \\
  tools/dev/kwin-shot.sh build OUT light-run-controls-switcher
("switcher" in the name: only a Shelf session has the shell's shortcuts). Without part names it does them all."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402
import dbus  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
PARTS = sys.argv[2:] or ["windows", "menus", "scroll", "inactive"]
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
CONF = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"
os.environ["PATH"] = str(Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix/bin") + ":" + os.environ["PATH"]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE")
CTRL, ALT, SHIFT, META, W, M, N, TAB = 29, 56, 42, 125, 17, 50, 49, 15
bus = dbus.SessionBus()
dev = dbus.Interface(bus.get_object("org.kde.KWin", "/ShelfDevInput"), "org.shelf.DevInput")
frames = dbus.Interface(bus.get_object("org.kde.KWin", "/ShelfFrames"), "org.shelf.Frames")
apps = []


def shot(name):
    return ui.capture(f"{MODE}-{name}")


def changed(a, b, box=None, by=24):
    im = [Image.open(p).convert("RGB") for p in (a, b)]
    d = ImageChops.difference(*(i.crop(box) if box else i for i in im)).convert("L")
    return sum(d.point(lambda v: 255 if v > by else 0).histogram()[255:])


def chord(*codes, settle=0.6):
    ui.pointer(*[x for c in codes for x in ("keydown", c, "wait", 30)], *[x for c in reversed(codes) for x in ("keyup", c, "wait", 30)])
    time.sleep(settle)


def start(*cmd, **env):
    log = open(f"{ui.OUT}/{Path(cmd[0]).name}.log", "ab")
    p = subprocess.Popen(cmd, env=os.environ | env, stdout=log, stderr=log)
    apps.append(p)
    return p


def windows(app):
    """[caption, minimized] of an app's ordinary windows"""
    return json.loads(ui.kwin_js("print(JSON.stringify(workspace.windowList().filter(w => !w.deleted && w.normalWindow && w.resourceClass.includes(%s))"
                                 ".map(w => [w.caption, w.minimized])))" % json.dumps(app)).splitlines()[-1])


def activate(match):
    ui.kwin_js("for (const w of workspace.windowList()) if ((w.resourceClass + ' ' + w.caption).includes(%s)) { workspace.activeWindow = w; break }" % json.dumps(match))
    time.sleep(0.6)


def place(match, x, y, w, h):
    ui.kwin_js("for (const w of workspace.windowList()) if ((w.resourceClass + ' ' + w.caption).includes(%s)) { w.frameGeometry = {x: %d, y: %d, width: %d, height: %d}; break }"
               % (json.dumps(match), x, y, w, h))
    time.sleep(0.8)


def end_apps():
    for p in apps:
        if p.poll() is None:
            p.kill()
    apps.clear()
    time.sleep(0.8)


def setting(**values):
    """[Scroll] in shell.conf, as Settings writes it: a new file over the old one"""
    text = CONF.read_text() if CONF.exists() else ""
    rest = text.split("[Scroll]")[0]
    new = CONF.with_suffix(".new")
    new.write_text(rest.rstrip() + "\n\n[Scroll]\n" + "".join(f"{k}={v}\n" for k, v in values.items()))
    new.replace(CONF)
    time.sleep(0.6)


# ---------------------------------------------------------------- Close All, Minimize All, slow Genie
def part_windows():
    docs = home / "Documents"
    docs.mkdir(parents=True, exist_ok=True)
    for i in (1, 2, 3):
        (docs / f"w{i}.txt").write_text(f"file {i}\n")
    start("shelf-textedit", str(docs / "w1.txt"))
    ui.window("w1.txt", 20)
    for i in (2, 3):
        subprocess.run(["shelf-textedit", str(docs / f"w{i}.txt")], timeout=20)
        ui.window(f"w{i}.txt")
    activate("w2.txt")
    ui.type_text("precious")
    time.sleep(0.4)
    ui.check("one of three has unsaved text", any("Edited" in c for c, _ in windows("textedit")), windows("textedit"))
    chord(META, ALT, M, settle=2)
    ui.check("Opt+Cmd+M minimizes them all", len(windows("textedit")) == 3 and all(m for _, m in windows("textedit")), windows("textedit"))
    activate("w1.txt")
    time.sleep(1.2)
    chord(META, ALT, W, settle=2)
    left = windows("textedit")
    shot("close-all-asks")
    ui.check("Opt+Cmd+W closes the saved ones and asks about the other", len(left) == 1 and "w2" in left[0][0], left)
    ui.check("its text is still there and not on disk", apps[0].poll() is None and (docs / "w2.txt").read_text() == "file 2\n")
    ui.key(ui.ESC, 1)
    ui.check("Cancel keeps the window with its text", len(windows("textedit")) == 1 and "Edited" in windows("textedit")[0][0], windows("textedit"))
    chord(CTRL, 31, settle=1)
    ui.check("and it can still be saved", "precious" in (docs / "w2.txt").read_text(), (docs / "w2.txt").read_text())
    end_apps()

    # Shift slows Genie down: how long the flight takes, from KWin's frames
    start("shelf-calculator")
    g = ui.window("org.shelf.calculator", 20)
    time.sleep(1.5)
    took = {}
    for name, mods in (("plain", ()), ("shift", (SHIFT,))):
        activate("org.shelf.calculator")
        time.sleep(1)
        light = a11y.find("alculator", "Minimize", wait=3) or [27, 10, 12, 12]
        x, y = g[0] + light[0] + light[2] // 2, g[1] + light[1] + light[3] // 2
        ui.move(x, y)
        frames.Start()
        ui.pointer(*[a for k in mods for a in ("keydown", k)], "wait", 60, "move", x, y, "wait", 60, "click", "wait", 500, *[a for k in mods for a in ("keyup", k)])
        time.sleep(0.6 if not mods else 5.5)
        out = json.loads(str(frames.Stop()))["outputs"][0]["intervalsMs"]
        took[name] = sum(d for d in out if d < 60)
        ui.check(f"minimized ({name})", windows("calculator")[0][1], windows("calculator"))
        if mods:
            activate("org.shelf.calculator")
    ui.check("Shift+click plays Genie slowly", took["shift"] > 3 * took["plain"] and took["shift"] > 2500, {k: round(v) for k, v in took.items()})
    end_apps()


# ---------------------------------------------------------------- the menu bar's menus
def part_menus():
    (home / "Documents").mkdir(parents=True, exist_ok=True)
    f = home / "Documents/menu.txt"
    f.write_text("text\n")
    start("shelf-textedit", str(f))
    ui.window("menu.txt", 20)
    time.sleep(1.5)
    idle = shot("menus-idle")
    ui.shell("OpenMenu", "apple")
    time.sleep(0.8)
    a = shot("menus-apple")
    panel = (0, 28, 420, 420)
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "keydown", str(ALT), "wait", "2500", "keyup", str(ALT)])
    time.sleep(1)
    b = shot("menus-apple-option")
    p.wait()
    time.sleep(0.4)
    c = shot("menus-apple-after")
    rows = changed(a, b, panel)
    ui.check("Option swaps About in place, and back", 150 < rows < 12000 and changed(a, c, panel) < 60, (rows, changed(a, c, panel)))
    # typing selects by name: "sy" is System Settings, "sl" Sleep
    ui.type_text("s")
    one = shot("menus-type-s")
    time.sleep(1.2)
    ui.type_text("sl")
    two = shot("menus-type-sl")
    ui.check("typing selects by name", changed(a, one, panel) > 800 and changed(one, two, panel) > 800, (changed(a, one, panel), changed(one, two, panel)))
    ui.key(ui.ESC, 0.6)
    ui.check("Escape closes it", changed(idle, shot("menus-closed"), panel) < 400)

    # Close becomes Close All in the app's own File menu
    ui.shell("OpenMenuAt", "2")
    time.sleep(0.8)
    a = shot("menus-file")
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "keydown", str(ALT), "wait", "2000", "keyup", str(ALT)])
    time.sleep(1)
    b = shot("menus-file-option")
    p.wait()
    ui.check("Option: Close is Close All in place", 100 < changed(a, b, (0, 28, 520, 600)) < 12000, changed(a, b, (0, 28, 520, 600)))
    ui.key(ui.ESC, 0.6)

    # press on a title, drag into the menu, let go: About This Computer opens
    before = len(json.loads(ui.kwin_js("print(JSON.stringify(workspace.windowList().filter(w => w.normalWindow).map(w => w.caption)))").splitlines()[-1]))
    drag = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, ("move", 20, 12, "wait", 100, "down", "wait", 700, "move", 60, 30, "wait", 60, "move", 80, 46, "wait", 60, "move", 82, 49, "wait", 1500, "up", "wait", 50))])
    time.sleep(1.6)
    held = shot("menus-drag")
    drag.wait()
    time.sleep(1.5)
    after = json.loads(ui.kwin_js("print(JSON.stringify(workspace.windowList().filter(w => !w.deleted).map(w => w.caption)))").splitlines()[-1])
    ui.check("press, drag, release chooses", changed(idle, shot("menus-drag-done"), None) > 5000, (before, after, held))
    end_apps()


# ---------------------------------------------------------------- scrolling, in every app that has something to scroll
def long_text(n=400):
    return "".join(f"Line {i} of a long page that has to be scrolled\n" for i in range(n))


def scroll_target(name, match, point, prepare=None):
    g = ui.window(match, 25)
    if not g:
        ui.check(f"{name}: window", False)
        return
    activate(match)
    time.sleep(1.5)
    x, y = point(g)
    box = [int(max(g[0], x - 160)), int(g[1] + 90), int(min(g[0] + g[2] - 24, x + 160)), int(g[1] + g[3] - 30)]
    if prepare:
        prepare(g)
    edge = (int(g[0] + g[2] - 22), int(g[1] + 90), int(g[0] + g[2]), int(g[1] + g[3] - 30))
    ui.move(x, y, 1.2)
    rest = shot(f"scroll-{name}-0")
    # a wheel at the top: nothing moves, during or after
    ui.pointer("wheel", -15, 3, 30)
    time.sleep(0.03)
    top = [shot(f"scroll-{name}-1"), (time.sleep(0.5), shot(f"scroll-{name}-1b"))[1]]
    ui.check(f"{name}: the wheel stops dead at the top", all(changed(rest, t, box) < 200 for t in top), [changed(rest, t, box) for t in top])
    # two fingers past the top: it stretches while they pull, and springs back
    dev.Scroll(0.0, 260.0, 60, 12, True)
    time.sleep(0.55)
    pulled = shot(f"scroll-{name}-2-stretched")
    time.sleep(1.6)
    back = shot(f"scroll-{name}-3-back")
    ui.check(f"{name}: a touchpad stretches past the top", changed(rest, pulled, box) > 200, changed(rest, pulled, box))
    ui.check(f"{name}: ...and it springs back", changed(rest, back, box) < 200, changed(rest, back, box))
    # down: it goes on after the fingers left, the bar shows and goes
    dev.Scroll(0.0, -200.0, 20, 8, True)
    time.sleep(0.3)
    moving = shot(f"scroll-{name}-4-moving")
    time.sleep(0.25)
    ui.check(f"{name}: a touchpad scrolls", changed(rest, moving, box) > 200, changed(rest, moving, box))
    time.sleep(3.2)
    still, later = shot(f"scroll-{name}-5-still"), None
    time.sleep(0.4)
    later = shot(f"scroll-{name}-5b")
    ui.check(f"{name}: comes to rest", changed(still, later, box) < 50)
    setting(bars="always")
    always = shot(f"scroll-{name}-6-always")
    ui.check(f"{name}: Always shows the bar at once in the open app", changed(still, always, None, 6) > 100, changed(still, always, edge, 6))
    setting(bars="scrolling")
    time.sleep(1.4)
    gone = shot(f"scroll-{name}-7-gone")
    ui.check(f"{name}: When scrolling hides it again", changed(still, gone, None, 6) < changed(still, always, None, 6) / 2, changed(still, gone, edge, 6))


def part_scroll():
    setting(bars="scrolling")
    ui.move(5, 880)
    docs = home / "Documents"
    docs.mkdir(parents=True, exist_ok=True)
    (docs / "long.txt").write_text(long_text())
    many = home / "Many"
    many.mkdir(exist_ok=True)
    for i in range(220):
        (many / f"file {i:03}.txt").write_text("x")
    only = [p for p in os.environ.get("CONTROLS_APPS", "").split(",") if p]
    middle = lambda g: (g[0] + g[2] // 2 + 60, g[1] + g[3] // 2)

    def run(name, match, cmd, point=middle, prepare=None, wait=1.5, **env):
        if only and name not in only:
            return
        start(*cmd, **env)
        ui.window(match, 25)
        time.sleep(wait)
        try:
            scroll_target(name, match, point, prepare)
        except Exception as e:   # the other apps still get their turn
            ui.check(f"{name}: ran", False, repr(e))
        end_apps()

    run("textedit", "long.txt", ["shelf-textedit", str(docs / "long.txt")])

    def view(key):
        def f(g):
            ui.click(g[0] + g[2] - 60, g[1] + g[3] - 60)
            chord(CTRL, key, settle=1.2)
        return f

    run("finder-icons", "org.shelf.finder", ["shelf-finder", str(many)], prepare=view(2), wait=3)
    run("finder-list", "org.shelf.finder", ["shelf-finder", str(many)], prepare=view(3), wait=3)
    run("quicklook", "long.txt", ["shelf-quicklook", str(docs / "long.txt")], wait=3)
    run("settings", "org.shelf.settings", ["shelf-settings", "--pane", "appearance"], wait=3)
    run("activity-monitor", "org.shelf.activitymonitor", ["shelf-activity-monitor"], wait=3)
    run("terminal", "org.shelf.terminal", ["shelf-terminal", "-e", "bash", "-c", f"cat {docs}/long.txt; sleep 600"], wait=3)
    run("appstore", "org.shelf.appstore", ["shelf-appstore"], wait=4)
    pdf = docs / "long.pdf"
    Image.new("RGB", (600, 800), "white").save(pdf, save_all=True, append_images=[Image.new("RGB", (600, 800), c) for c in ("#dde", "#ded", "#edd", "#eed", "#dee")])
    run("preview", "long.pdf", ["shelf-preview", str(pdf)], wait=3)


# ---------------------------------------------------------------- a window behind another one
def part_inactive():
    start("shelf-settings", "--pane", "appearance")
    ui.window("org.shelf.settings", 25)
    time.sleep(3)
    place("org.shelf.settings", 20, 60, 760, 640)
    start("shelf-finder", str(home))
    ui.window("org.shelf.finder", 25)
    time.sleep(3)
    place("org.shelf.finder", 660, 90, 760, 620)
    finder = shot("inactive-settings-behind")
    activate("org.shelf.settings")
    settings = shot("inactive-finder-behind")

    def blue(path, box):
        im = Image.open(path).convert("RGB").crop(box)
        return sum(1 for r, g, b in im.getdata() if b > 170 and b - r > 90)
    left, right = (20, 60, 640, 700), (800, 90, 1420, 700)
    ui.check("Settings' accents turn grey behind Finder", blue(settings, left) > 4 * max(1, blue(finder, left)) , (blue(settings, left), blue(finder, left)))
    ui.check("Finder's sidebar turns grey behind Settings", changed(finder, settings, right) > 200, changed(finder, settings, right))
    end_apps()


time.sleep(4)
ui.hold_pointer()
for part in PARTS:
    try:
        globals()["part_" + part]()
    except Exception as e:
        ui.check(f"{part} ran to its end", False, repr(e))
        end_apps()
ui.finish()
