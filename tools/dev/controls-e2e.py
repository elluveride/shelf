#!/usr/bin/env python3
"""Scroll bars, menus, window shortcuts and inactive windows, with real pointer, wheel, touchpad and keys in the nested KWin:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> SHELF_POINTING=touchpad
  SHOT_APP_CMD='python3 tools/dev/controls-e2e.py light windows menus scroll inactive' SHOT_APP_WAIT=500 SHOT_APP_EXITS=1 \\
  SHELL_WRAP="env PATH=OUT/prefix/bin:$PATH" tools/dev/kwin-shot.sh build OUT light-run-controls-switcher
(SHELL_WRAP: what the shell starts must be this build too. Settings runs once: an installed one, opened by the shell, took the later calls.)
("switcher" in the name: only a Shelf session has the shell's shortcuts). Without part names it does them all."""
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402
import dbus  # noqa: E402
from PIL import Image, ImageChops, ImageDraw  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
PARTS = sys.argv[2:] or ["windows", "menus", "submenu", "finder", "scroll", "bar", "settings", "inactive"]
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
CONF = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"
os.environ["PATH"] = str(Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix/bin") + ":" + os.environ["PATH"]
assert "/prefix/bin/" in str(shutil.which("shelf-settings")), "this build, not the installed one: " + str(shutil.which("shelf-settings"))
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


def hold(*steps):
    """keys or pointer steps while the script goes on"""
    return subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, steps)])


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


def drafts():
    """the text of every text view TextEdit has open, as a screen reader gets it"""
    found = set()
    for node, *_ in a11y.walk(a11y.app("textedit", 3) or a11y.app("TextEdit", 3)):
        text = node.get_text_iface()
        if text:
            found.add(a11y.Atspi.Text.get_text(text, 0, -1).strip().lower())      # TextEdit capitalizes
    return found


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
    # two drafts that were never saved: only these can lose text (a named file is saved on closing, as on a Mac)
    activate("w1.txt")
    time.sleep(1.2)
    both = {"precious one", "precious two"}
    for word in sorted(both):
        chord(CTRL, N, settle=1.5)
        ui.type_text(word)
        time.sleep(0.4)
    ui.check("three files and two drafts", len(windows("textedit")) == 5, windows("textedit"))
    for again in ("", " again"):
        chord(META, ALT, W, settle=2.5)
        left = windows("textedit")
        shot("close-all-asks" + again.strip())
        docs_left = [c for c, _ in left if "Untitled" in c]
        ui.check(f"Opt+Cmd+W{again} leaves the drafts, each with its own question", len(docs_left) == 2 and len(left) == 4, left)
        ui.check(f"both drafts still have their text{again}", both <= drafts(), drafts())
        for _ in docs_left:      # Cancel in the one in front, then in the other
            ui.key(ui.ESC, 1)
            ui.kwin_js("const l = workspace.windowList().filter(w => w.normalWindow && w.resourceClass.includes('textedit') && w !== workspace.activeWindow); if (l.length) workspace.activeWindow = l[0]")
            time.sleep(0.6)
        ui.check(f"Cancel keeps both{again}", len(windows("textedit")) == 2 and apps[0].poll() is None and both <= drafts(), drafts())
    # the same from the File menu: Option held, a click on what is Close All then
    ui.shell("OpenMenuAt", "2")
    time.sleep(0.8)
    held = hold("keydown", ALT, "wait", 1500, "keyup", ALT)
    time.sleep(0.5)
    ui.click(160, 155, 0.3)
    held.wait()
    time.sleep(1.5)
    left = windows("textedit")
    ui.check("Option in the File menu: Close All asks once for each draft", len(left) == 4 and both <= drafts(), left)
    ui.check("the edited file was saved, not dropped", "precious" in (docs / "w2.txt").read_text(), (docs / "w2.txt").read_text())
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
    ui.check("Option swaps About in place, and back", 150 < rows < 12000 and changed(a, c, panel) < rows / 2, (rows, changed(a, c, panel)))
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
    ui.check("Option: Close is Close All in place", 40 < changed(a, b, (0, 28, 520, 600)) < 12000, changed(a, b, (0, 28, 520, 600)))
    ui.key(ui.ESC, 0.6)

    # with a menu open, hovering goes to the next title's menu
    ui.shell("OpenMenuAt", "2")
    time.sleep(0.6)
    one = shot("menus-hover-1")
    ui.move(135, 14, 0.3)
    ui.move(180, 14, 0.6)
    two = shot("menus-hover-2")
    n = (changed(one, two, (118, 40, 150, 330)), changed(one, two, (300, 40, 330, 200)))
    ui.check("hovering another title opens its menu", n[0] > 1000 and n[1] > 300, n)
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
    ui.quit_apps("shelf-settings")
    end_apps()


def part_submenu():
    """the safe triangle: TextEdit's File > Open Recent"""
    f = home / "recent.txt"
    f.write_text("text\n")
    start("shelf-textedit", str(f))
    ui.window("recent.txt", 20)
    time.sleep(1.5)
    beside = (292, 60, 420, 330)
    ui.shell("OpenMenuAt", "2")
    time.sleep(0.8)
    closed = shot("sub-0-closed")
    ui.move(200, 100, 0.2)
    ui.move(200, 120, 0.8)
    opened = shot("sub-1-open")
    ui.check("a submenu opens on hovering", changed(closed, opened, beside) > 1500, changed(closed, opened, beside))
    # over the rows below, towards the submenu
    ui.pointer(*[a for k in range(1, 10) for a in ("move", 200 + 9 * k, 120 + 4 * k, "wait", 12)])
    time.sleep(0.05)
    aimed = shot("sub-2-aimed")
    ui.check("it stays while the pointer heads for it across another row", changed(opened, aimed, beside) < 1500 and changed(closed, aimed, beside) > 1500,
             (changed(opened, aimed, beside), changed(closed, aimed, beside)))
    ui.move(200, 120, 0.8)
    ui.pointer(*[a for k in range(1, 9) for a in ("move", 200, 120 + 8 * k, "wait", 12)])
    time.sleep(0.3)
    down = shot("sub-3-straight-down")
    ui.check("straight down it closes", changed(closed, down, beside) < 400, changed(closed, down, beside))
    ui.key(ui.ESC)
    end_apps()


def part_longmenu():
    """on a display too low for the menu (SHOT_H=260)"""
    ui.shell("OpenMenu", "apple")
    time.sleep(0.8)
    top = shot("long-1-top")
    ui.move(100, 150, 0.2)
    ui.move(100, 159, 1.5)     # the menu ends above the Dock
    end = shot("long-2-end")
    area = (14, 60, 190, 148)
    ui.check("resting on the arrow brings the end into sight", changed(top, end, area) > 1500, changed(top, end, area))
    ui.move(100, 150, 0.2)
    ui.move(100, 44, 1.5)
    ui.move(600, 200, 0.3)
    back = shot("long-3-back")
    ui.check("and the other one the start", changed(top, back, area) < 400, changed(top, back, area))
    ui.key(107, 0.4)      # End
    ui.check("End scrolls to the last row", changed(end, shot("long-4-key-end"), (14, 60, 190, 140)) < 400)
    ui.key(ui.ESC)


def part_finder():
    """a context menu (names, press-drag-release) and the sidebar's sections"""
    many = home / "Few"
    many.mkdir(exist_ok=True)
    for n in ("alpha", "beta", "gamma"):
        (many / f"{n}.txt").write_text("x")
    start("shelf-finder", str(many))
    g = ui.window("org.shelf.finder", 25)
    time.sleep(3)
    icon = a11y.find("finder", "alpha.txt*") or [170, 60, 100, 100]
    x, y = g[0] + icon[0] + icon[2] // 2, g[1] + icon[1] + min(40, icon[3] // 2)

    def infos():
        return [c for c, _ in windows("finder") if "Info" in c]

    def no_infos():
        for _ in infos():
            activate("Info")
            chord(CTRL, W)
        activate("Few")
    ui.click(x, y)
    ui.pointer("move", x, y + 1, "wait", 50, "down", "right", "wait", 60, "up", "right")
    time.sleep(0.8)
    row = a11y.find("finder", "Get Info")
    ui.check("Get Info is a menu item with a name", bool(row), row)
    shot("finder-menu")
    ui.type_text("get")
    time.sleep(0.3)
    shot("finder-menu-typed")
    ui.key(28, 1.5)
    ui.check("context menu: typing 'get' and Return is Get Info", len(infos()) == 1, windows("finder"))
    no_infos()
    if row:
        tx, ty = x + row[0] + row[2] // 2, y + 1 + row[1] + row[3] // 2      # a popup's own coordinates
        way = [a for k in range(1, 11) for a in ("move", round(x + (tx - x) * k / 10), round(y + (ty - y) * k / 10), "wait", 25)]
        ui.pointer("move", x, y + 1, "wait", 80, "down", "right", "wait", 500, *way, "wait", 200, "up", "right")
        time.sleep(1.5)
        ui.check("press, drag, release on Get Info", len(infos()) == 1, windows("finder"))
        no_infos()
    # near the lower right corner of the screen the menu opens where there is room
    place("Few", 700, 330, 730, 560)
    g = ui.window("Few")
    ui.move(5, 895, 0.3)
    bare = shot("edge-0")
    cx, cy = 1415, 790
    ui.pointer("move", cx, cy, "wait", 60, "down", "right", "wait", 60, "up", "right")
    time.sleep(0.8)
    d = ImageChops.difference(*[Image.open(p).convert("RGB") for p in (bare, shot("edge-1"))]).convert("L").point(lambda v: 255 if v > 24 else 0)
    b = d.getbbox() or (0, 0, 0, 0)
    ui.check("a context menu at the screen's corner stays inside", b[2] - b[0] > 200 and b[2] <= 1432 and b[3] <= 892, b)
    ui.key(ui.ESC)
    # typing selects by name, grey behind another window
    place("Few", 200, 90, 900, 600)
    g = ui.window("Few")
    ui.click(g[0] + 700, g[1] + 450)
    ui.move(5, 895, 0.3)
    none = shot("type-0")
    ui.type_text("be")
    time.sleep(0.4)
    beta = shot("type-1-beta")
    time.sleep(1.5)
    ui.type_text("al")
    time.sleep(0.4)
    alpha = shot("type-2-alpha")
    half = (int(g[0] + 160), int(g[1] + 60), int(g[0] + g[2] - 30), int(g[1] + g[3] - 60))
    n = (changed(none, beta, half), changed(beta, alpha, half), changed(none, alpha, half))
    ui.check("typing in the folder selects by name", all(v > 300 for v in n), n)
    # a sidebar section closes, is remembered, and opens
    head = a11y.find("finder", "Favorites", role="button") or a11y.find("finder", "Favorites", role="push button")
    ui.check("the section's header is a button with a name", bool(head), head)
    if head:
        side = (int(g[0] + 4), int(g[1] + 60), int(g[0] + 150), int(g[1] + g[3] - 20))
        ui.move(g[0] + 400, g[1] + 300, 0.5)
        plain = shot("sidebar-0")
        hx, hy = g[0] + head[0] + head[2] // 2, g[1] + head[1] + head[3] // 2
        ui.move(hx, hy, 0.6)
        n = changed(plain, shot("sidebar-1-hover"), side)
        ui.check("its chevron comes on hovering", 10 < n < 600, n)
        ui.click(hx, hy, 0.8)
        n = changed(plain, shot("sidebar-2-closed"), side)
        ui.check("a click folds the section", n > 3000, n)
        time.sleep(1.5)
        kept = json.loads((Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/finder.json").read_text()).get("closedSections")
        ui.check("and Finder remembers it", kept == ["Favorites"], kept)
        ui.click(hx, hy, 0.8)
        ui.move(g[0] + 400, g[1] + 300, 0.5)
        n = changed(plain, shot("sidebar-3-open"), side)
        ui.check("another opens it", n < 100, n)
    end_apps()


# ---------------------------------------------------------------- scrolling, in every app that has something to scroll
def long_text(n=400):
    return "".join(f"Line {i} of a long page that has to be scrolled\n" for i in range(n))


LIVE = {"activity-monitor"}      # its numbers change all the time: less is asked of "the same as before"
NO_STRETCH = {"terminal"}        # Konsole's view moves by whole lines and has no picture beyond its ends


def scroll_target(name, match, point, prepare=None):
    g = ui.window(match, 25)
    if not g:
        ui.check(f"{name}: window", False)
        return
    activate(match)
    time.sleep(1.5)
    x, y = point(g)
    box = [int(g[0] + 8), int(g[1] + 90), int(g[0] + g[2] - 24), int(g[1] + g[3] - 30)]
    if prepare:
        prepare(g)
    edge = (int(g[0] + g[2] - 22), int(g[1] + 90), int(g[0] + g[2]), int(g[1] + g[3] - 30))
    ui.move(x, y, 1.2)
    rest = shot(f"scroll-{name}-0")
    # a wheel at the top: nothing moves, during or after
    ui.pointer("wheel", -15, 3, 30)
    time.sleep(0.03)
    top = [shot(f"scroll-{name}-1"), (time.sleep(0.5), shot(f"scroll-{name}-1b"))[1]]
    if name not in LIVE | NO_STRETCH:   # Terminal starts at its end
        ui.check(f"{name}: the wheel stops dead at the top", all(changed(rest, t, box) < 200 for t in top), [changed(rest, t, box) for t in top])
    # two fingers past the top: it stretches while they pull, and springs back
    dev.Scroll(0.0, 260.0, 60, 12, True)
    time.sleep(0.55)
    pulled = shot(f"scroll-{name}-2-stretched")
    time.sleep(1.6)
    back = shot(f"scroll-{name}-3-back")
    if name not in NO_STRETCH:
        ui.check(f"{name}: a touchpad stretches past the top", changed(rest, pulled, box) > 200, changed(rest, pulled, box))
        most = changed(rest, pulled, box) * 0.8 if name in LIVE else 200
        ui.check(f"{name}: ...and it springs back", changed(rest, back, box) < most, changed(rest, back, box))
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
    if name not in LIVE:
        ui.check(f"{name}: comes to rest", changed(still, later, box) < 50, changed(still, later, box))
    setting(bars="always")
    always = shot(f"scroll-{name}-6-always")
    ui.check(f"{name}: Always shows the bar at once in the open app", changed(still, always, edge, 6) > 100, changed(still, always, edge, 6))
    setting(bars="scrolling")
    time.sleep(1.4)
    gone = shot(f"scroll-{name}-7-gone")
    ui.check(f"{name}: When scrolling hides it again", changed(still, gone, edge, 6) < changed(still, always, edge, 6) / 2, changed(still, gone, edge, 6))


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
    fixtures = Path(__file__).resolve().parents[2] / "apps/appstore/tests/fixtures/appstream.xml"
    run("appstore", "org.shelf.appstore", ["shelf-appstore", "--standalone", "--demo", "--offline", "--page", "app:org.example.Paint"], wait=4, SHELF_APPSTORE_APPSTREAM=str(fixtures))
    pages = []
    for n in range(6):
        im = Image.new("RGB", (600, 800), "white")
        for y in range(20, 790, 24):
            ImageDraw.Draw(im).text((40, y), f"Page {n + 1}, line {y // 24}: a page with something on it", fill="black")
        pages.append(im)
    pages[0].save(docs / "long.pdf", save_all=True, append_images=pages[1:])
    run("preview", "long.pdf", ["shelf-preview", str(docs / "long.pdf")], wait=3, prepare=lambda g: [ui.click(g[0] + 624, g[1] + 26, settle=0.4) for _ in range(3)] and ui.move(*middle(g)))   # zoom in: a page that fits doesn't scroll


def part_bar():
    """clicking in the bar, Option, dragging the knob, widening: one Qt Widgets and one QML app"""
    docs, many = home / "Documents", home / "Many"
    for d in (docs, many):
        d.mkdir(parents=True, exist_ok=True)
    (docs / "long.txt").write_text(long_text())
    for i in range(220):
        (many / f"file {i:03}.txt").write_text("x")
    for name, match, cmd, view, first in (("textedit", "long.txt", ["shelf-textedit", str(docs / "long.txt")], None, 34), ("finder-list", "org.shelf.finder", ["shelf-finder", str(many)], 3, 75)):
        setting(bars="always", click="page")
        start(*cmd)
        g = [int(v) for v in ui.window(match, 25)]
        time.sleep(3)
        if view:
            chord(CTRL, view, settle=1.5)
        x, low = g[0] + g[2] - 7, g[1] + g[3] - 40

        def knob(tag):
            """[top, bottom, width] of the knob: what stands out from the track beside it"""
            im = Image.open(shot(f"bar-{name}-{tag}")).convert("L")
            ys = [y for y in range(g[1] + first, g[1] + g[3] - 14) if abs(im.getpixel((x, y)) - track[0]) > 40] if track else []
            if not track:
                track.append(im.getpixel((x, low)))
                return knob(tag)
            row = (ys[0] + ys[-1]) // 2
            return [ys[0], ys[-1], sum(abs(im.getpixel((c, row)) - track[0]) > 40 for c in range(x - 9, x + 7))]
        track = []
        ui.move(g[0] + 200, g[1] + 200, 1)
        top = knob("0")
        ui.move(x, low, 0.6)
        wide = knob("1-hover")
        ui.check(f"{name}: the bar widens under the pointer", wide[2] >= top[2] + 3, (top, wide))
        ui.click(x, low, 0.8)
        page = knob("2-page")
        ui.check(f"{name}: a click goes on a page", 0 < page[0] - top[0] < 0.35 * (low - top[0]), (top, page))
        hold("keydown", ALT, "wait", 900, "keyup", ALT)
        time.sleep(0.2)
        ui.click(x, low, 1)
        spot = knob("3-option")
        ui.check(f"{name}: with Option it goes to the spot", spot[0] <= low <= spot[1] + 14, (low, spot))
        ui.pointer("move", x, (spot[0] + spot[1]) // 2, "wait", 80, "down", *[a for k in range(1, 11) for a in ("move", x, round((spot[0] + spot[1]) / 2 - 20 * k), "wait", 15)], "wait", 60, "up")
        time.sleep(0.5)
        drawn = knob("4-dragged")
        ui.check(f"{name}: dragging the knob takes the page along", abs((spot[0] - drawn[0]) - 200) < 12, (spot, drawn))
        setting(bars="always", click="spot")
        ui.click(x, g[1] + 100, 1)
        up = knob("5-spot")
        ui.check(f"{name}: set to the spot, a plain click goes there", up[0] <= g[1] + 100 <= up[1] + 8, up)
        end_apps()


def part_settings():
    """Settings > Appearance > Show scroll bars, with TextEdit open beside it"""
    setting(bars="scrolling")
    f = home / "beside.txt"
    f.write_text(long_text())
    start("shelf-textedit", str(f))
    t = [int(v) for v in ui.window("beside.txt", 20)]
    start("shelf-settings", "--pane", "appearance")
    ui.window("org.shelf.settings", 25)
    time.sleep(3)
    place("beside.txt", 780, 60, 600, 640)
    place("org.shelf.settings", 20, 60, 740, 690)
    t = [int(v) for v in ui.window("beside.txt")]
    g = ui.window("org.shelf.settings")
    activate("org.shelf.settings")
    ui.move(g[0] + 500, g[1] + 400)
    ui.pointer("wheel", 15, 40, 8)
    time.sleep(1.2)
    edge = (t[0] + t[2] - 18, t[1] + 40, t[0] + t[2] - 1, t[1] + t[3] - 20)
    before = shot("settings-0")
    row = a11y.find("ettings", "Show scroll bars*")
    ui.check("the row is there", bool(row), row)
    names = [(r, n, b) for _, r, n, _, b in a11y.walk(a11y.app("ettings")) if "croll" in n]
    x, y = g[0] + g[2] - 60, None
    if names:
        y = g[1] + names[0][2][1] + names[0][2][3] // 2
    print("ROWS", names, g, flush=True)
    if y:
        ui.click(x, y, 0.8)
        shot("settings-1-popup")
        ui.type_text("alw")
        ui.key(28, 1.2)
        after = shot("settings-2-always")
        ui.check("Always is written down", "bars=always" in CONF.read_text(), CONF.read_text()[-80:])
        ui.check("the open TextEdit shows its bar at once", changed(before, after, edge, 6) > 300, changed(before, after, edge, 6))
    end_apps()


# ---------------------------------------------------------------- frame times at 240 Hz
def part_frames():
    """Where they can't be drawn in time frames are missing: KWin's time between frames while something scrolls or a menu opens."""
    subprocess.run(["kscreen-doctor", "output.1.addCustomMode.1440.900.240000.reduced"], stdout=subprocess.DEVNULL)
    subprocess.run(["kscreen-doctor", "output.1.mode.2"], stdout=subprocess.DEVNULL)
    time.sleep(2)
    docs, many = home / "Documents", home / "Many"
    for d in (docs, many):
        d.mkdir(parents=True, exist_ok=True)
    (docs / "long.txt").write_text(long_text())
    for i in range(220):
        (many / f"file {i:03}.txt").write_text("x")

    def measure(name, act, span, before=lambda: None):
        gaps = []
        for _ in range(5):
            before()
            frames.Start()
            act()
            time.sleep(span)
            out = json.loads(str(frames.Stop()))["outputs"][0]["intervalsMs"]
            gaps += [g for g in out if g < 60]        # longer: nothing moved
            time.sleep(1.5)
        gaps.sort()
        p = lambda q: gaps[min(len(gaps) - 1, int(q * len(gaps)))] if gaps else float("nan")
        print(f"FRAMES {name}: n={len(gaps)} p50={p(.5):.2f} p95={p(.95):.2f} p99={p(.99):.2f} max={gaps[-1] if gaps else 0:.1f} ms", flush=True)
        return p(.95)

    slow = {}
    only = [p for p in os.environ.get("CONTROLS_APPS", "").split(",") if p]
    for name, match, cmd, key in (("finder-list", "org.shelf.finder", ["shelf-finder", str(many)], 3), ("textedit", "long.txt", ["shelf-textedit", str(docs / "long.txt")], None),
                                  ("settings", "org.shelf.settings", ["shelf-settings", "--pane", "appearance"], None)):
        if only and name not in only:
            continue
        start(*cmd)
        g = ui.window(match, 25)
        time.sleep(3)
        if key:
            chord(CTRL, key, settle=1.5)
        ui.move(g[0] + g[2] // 2 + 60, g[1] + g[3] // 2)
        way = [-1]

        def fling():
            dev.Scroll(0.0, 300.0 * way[0], 60, 4, True)
            way[0] = -way[0]

        def turn():
            ui.pointer("wheel", 15 * way[0], 10, 40)
            way[0] = -way[0]
        slow[f"{name} touchpad"] = measure(f"{name} touchpad", fling, 0.6)
        slow[f"{name} wheel"] = measure(f"{name} wheel", turn, 0.1)
        end_apps()
    start("shelf-textedit", str(docs / "long.txt"))
    ui.window("long.txt", 25)
    time.sleep(2)
    # a menu has nothing to draw between two rows; what moves is its fading away
    slow["menu closing"] = measure("menu closing", lambda: ui.key(ui.ESC, 0), 0.5, lambda: (ui.shell("OpenMenu", "apple"), time.sleep(0.8)))
    end_apps()
    ui.check("95 % of the frames are on time (4.17 ms)", all(v < 4.6 for v in slow.values()), {k: round(v, 2) for k, v in slow.items()})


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
    controls = ((506, 414, 606, 423), (558, 616, 600, 656))      # the Liquid Glass slider, the ring of the icon style
    seen = []
    for i in range(6):
        for front, wants in (("org.shelf.finder", False), ("org.shelf.settings", True)):
            activate(front)
            now = shot("inactive-toggle")
            seen.append([wants] + [blue(now, box) > 100 for box in controls])
    ui.check("Settings' slider and ring are grey behind Finder, blue in front, six times", all(a == b == c for a, b, c in seen), seen)
    right = (800, 90, 1420, 700)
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
