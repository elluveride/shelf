#!/usr/bin/env python3
"""Everything that belongs to one display, tried on both, with the second one below the first (the owner's desk):
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHELL_WRAP='env SHELF_SESSION=1' SHOT_KWIN_ARGS='--output-count 2' SHOT_DESKTOP=1 SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/two-screens.py dark' tools/dev/kwin-shot.sh build OUT dark-run-two -- --demo"""
import glob
import json
import os
import subprocess
import sys
import time

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
ONLY = sys.argv[2:]
W, H = 1440, 900
TOP, LOW = "Virtual-0", "Virtual-1"
DESK = os.path.join(os.path.dirname(os.environ["XDG_CONFIG_HOME"]), "desktop")
procs = []


def shell_windows():
    out = ui.kwin_js('print(JSON.stringify(workspace.windowList().filter(w => !w.deleted && !w.hidden && w.resourceClass.includes("shelf-shell"))'
                     '.map(w => [String(w.internalId), w.frameGeometry.x, w.frameGeometry.y, w.frameGeometry.width, w.frameGeometry.height])))')
    return {r[0]: r[1:] for r in json.loads(out.splitlines()[-1])}


def opened(before):
    """Geometries of the shell's surfaces that weren't there before."""
    return [g for k, g in shell_windows().items() if k not in before]


def on(geo):
    return LOW if geo[1] + geo[3] / 2 >= H else TOP


def y0(screen):
    return H if screen == LOW else 0


def all_on(name, before, screen):
    g = opened(before)
    ui.check(f"{name} opens on {screen}", bool(g) and all(on(x) == screen for x in g), g)


def close():
    ui.shell("CloseAll")
    time.sleep(0.7)


def prop(match, expr):
    return ui.kwin_js(f'for (const w of workspace.windowList()) if ((w.resourceClass + " " + w.caption).includes("{match}")) {{ print(JSON.stringify({expr})); break }}')


def place(match, x, y, w=700, h=420):
    ui.kwin_js(f'for (const w of workspace.windowList()) if ((w.resourceClass + " " + w.caption).includes("{match}")) '
               f'{{ w.frameGeometry = {{x: {x}, y: {y}, width: {w}, height: {h}}}; workspace.activeWindow = w }}')
    time.sleep(0.6)


def section(f):
    if not ONLY or f.__name__ in ONLY:
        print("--", f.__name__, flush=True)
        f()
        close()


def popups():
    place("inder", 100, 120, 600, 400)
    place("Decorated", 100, 160, 600, 400)
    for s in (LOW, TOP):
        for name, x, y, press in (("Apple menu", 26, 12, "click"), ("Control Center", 1243, 12, "click"), ("Notification Center", 1360, 12, "click"),
                                   ("Spotlight", 1213, 12, "click"), ("desktop menu", 900, 450, ["click", "right"])):
            b = shell_windows()
            ui.pointer("move", x - 3, y0(s) + y + 2, "wait", 60, "move", x, y0(s) + y, "wait", 100, *([press] if isinstance(press, str) else press))
            time.sleep(1.0)
            all_on(name, b, s)
            if s == LOW:
                ui.capture(f"two-{MODE}-{name.replace(' ', '-').lower()}")
            close()
    # one open on the upper display, then a click on the lower bar: it moves, without a leftover
    ui.click(26, 12, 0.8)
    b = shell_windows()
    ui.click(1360, H + 12, 1.0)
    all_on("straight from a menu on the other display: Notification Center", b, LOW)
    ui.check("the menu above is gone", len([g for g in shell_windows().values() if g[1] < H and g[3] > 800 and g[1] > 0]) == 0)
    close()
    time.sleep(1.8)
    b = shell_windows()
    ui.shell("ShowSpotlight", "")
    time.sleep(1)
    all_on("Spotlight from the keyboard, later", b, TOP)


def finder_menu():
    place("inder", 300, H + 150)
    a = Image.open(ui.capture(f"two-{MODE}-finder-0")).convert("RGB")
    ui.pointer("move", 940, H + 520, "wait", 200, "move", 944, H + 522, "wait", 200, "click", "right", "wait", 700)
    b = Image.open(ui.capture(f"two-{MODE}-finder-1-menu")).convert("RGB")
    place("Decorated", 100, 160, 500, 300)
    time.sleep(0.6)
    c = Image.open(ui.capture(f"two-{MODE}-finder-2-other-window")).convert("RGB")
    from PIL import ImageChops, ImageStat
    box = (560, H + 260, 990, H + 560)
    diff = lambda x, y: ImageStat.Stat(ImageChops.difference(x.crop(box), y.crop(box)).convert("L")).mean[0]
    ui.check("Finder's menu opens", diff(a, b) > 0.8, round(diff(a, b), 2))
    ui.check("and closes when another window is clicked", diff(a, c) < diff(a, b) / 2, round(diff(a, c), 2))


def dock():
    for s in (LOW, TOP):
        b = shell_windows()
        ui.pointer("move", 700, y0(s) + 860, "wait", 300, "move", 704, y0(s) + 862, "wait", 400, "click", "right")
        time.sleep(1)
        all_on("Dock menu", b, s)
        if s == LOW:
            ui.capture(f"two-{MODE}-dock-menu")
        close()


def genie():
    for s in (LOW, TOP):
        place("Decorated", 300, y0(s) + 150)
        time.sleep(0.8)
        ui.kwin_js('for (const w of workspace.windowList()) if (w.caption.includes("Decorated")) w.minimized = true')
        ui.capture(f"two-{MODE}-genie-{s}")
        time.sleep(1.2)
        g = json.loads(prop("Decorated", "w.iconGeometry") or "{}")
        ui.check(f"minimises into the Dock of {s}", g and y0(s) + 700 < g["y"] < y0(s) + H, g)
        a = Image.open(ui.capture(f"two-{MODE}-minimised-{s}"))
        ui.kwin_js('for (const w of workspace.windowList()) if (w.caption.includes("Decorated")) w.minimized = false')
        time.sleep(1.2)
        ui.check("and comes back there", ui.window("Decorated")[1] >= y0(s) and on(ui.window("Decorated")) == s, ui.window("Decorated"))


def tile():
    for s, other in ((LOW, TOP), (TOP, LOW)):
        for match, dx, dy in (("Decorated", 62, 16), ("inder", 72, 26)):
            place(match, 300, y0(s) + 150)
            x, y, w0, h0 = ui.window(match)
            b = shell_windows()
            ui.move(x + 300, y + 200)
            ui.move(x + dx, y + dy, 1.0)
            m = opened(b)
            ui.check(f"tile menu of {match} on {s}", len(m) == 1 and on(m[0]) == s and abs(m[0][0] - x) < 60 and 0 < m[0][1] - y < 60, m)
            if not m:
                continue
            m = m[0]
            if match == "Decorated":
                ui.capture(f"two-{MODE}-tilemenu-{s}")
            ui.click(m[0] + 60, m[1] + m[3] - 8 - 11, 1.2)   # the last row: Move to <other>
            g = ui.window(match)
            ui.check(f"Move to {other}", on(g) == other and g[2:] == [w0, h0], g)
            ui.check("inside that display", g[0] >= 0 and g[1] >= y0(other) + 24 and g[1] + g[3] <= y0(other) + H, g)
            ui.check("and active", match in ui.active_window(), ui.active_window())


def fullscreen():
    for s in (LOW, TOP):
        place("Decorated", 300, y0(s) + 150)
        ui.kwin_js('for (const w of workspace.windowList()) if (w.caption.includes("Decorated")) w.fullScreen = true')
        time.sleep(1.8)
        b = shell_windows()
        ui.pointer("move", 600, y0(s) + 300, "wait", 200, "move", 600, y0(s) + 40, "wait", 60, "move", 600, y0(s) + (1 if s == LOW else 0), "wait", 700)
        time.sleep(0.6)
        all_on("bar over a full-screen window", b, s)
        ui.capture(f"two-{MODE}-fullscreen-bar-{s}")
        b = shell_windows()
        ui.click(26, y0(s) + 12, 0.9)
        all_on("its Apple menu", b, s)
        ui.capture(f"two-{MODE}-fullscreen-menu-{s}")
        close()
        ui.move(600, y0(s) + 400, 1.0)
        ui.kwin_js('for (const w of workspace.windowList()) if (w.caption.includes("Decorated")) w.fullScreen = false')
        time.sleep(1.8)
        full = subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/ShelfGlass", "--method", "org.freedesktop.DBus.Properties.Get",
                               "org.shelf.Glass", "FullScreen"], capture_output=True, text=True).stdout.strip()
        ui.check("no display counts as full screen any more", "Virtual" not in full, full)
        im = Image.open(ui.capture(f"two-{MODE}-after-fullscreen-{s}")).convert("L")
        for d in (TOP, LOW):
            bar = im.crop((0, y0(d), 300, y0(d) + 24))
            ui.check(f"the menu bar of {d} is back", max(bar.tobytes()) > 200, max(bar.tobytes()))


def screenshots():
    def files():
        return set(glob.glob(f"{DESK}/Screenshot*.png"))
    b = files()
    ui.shell("Screenshot", 3)
    time.sleep(3)
    new = sorted(files() - b, key=len)
    ui.check("one file per display", len(new) == 2 and all(Image.open(f).size == (W, H) for f in new), [os.path.basename(f) for f in new])
    cap = Image.open(ui.capture(f"two-{MODE}-after-screenshot")).convert("RGB")
    if len(new) == 2:
        from PIL import ImageChops, ImageStat
        for f, s in zip(new, (TOP, LOW)):
            box = (400, y0(s), 1000, y0(s) + 600)
            d = ImageStat.Stat(ImageChops.difference(Image.open(f).convert("RGB").crop((400, 0, 1000, 600)), cap.crop(box))).mean
            ui.check(f"{os.path.basename(f)[-8:]} shows {s}", max(d) < 2, d)
    b = files()
    ui.shell("Screenshot", 4)
    time.sleep(1)
    ui.pointer("move", 400, H + 200, "wait", 200, "down", "wait", 60, "move", 500, H + 260, "wait", 60, "move", 720, H + 440, "wait", 300, "up", "wait", 200)
    time.sleep(2)
    new = files() - b
    ui.check("an area on the lower display", len(new) == 1 and all(abs(Image.open(f).size[0] - 320) < 3 and abs(Image.open(f).size[1] - 240) < 3 for f in new),
             [Image.open(f).size for f in new])


def overview():
    place("Decorated", 300, H + 150)
    place("inder", 200, 120, 900, 560)
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/component/kwin", "--method",
                    "org.kde.kglobalaccel.Component.invokeShortcut", "Shelf Mission Control"], check=True, stdout=subprocess.DEVNULL)
    time.sleep(1.5)
    ui.capture(f"two-{MODE}-mission-control")
    # a click on the window of the lower display
    ui.key(ui.ESC, 1.2)


def switcher():
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, ["keydown", ui.META, "wait", 100, "key", ui.TAB, "wait", 1500, "keyup", ui.META])])
    time.sleep(1)
    ui.capture(f"two-{MODE}-switcher")
    p.wait()
    time.sleep(0.5)


def banner():
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications",
                    "--method", "org.freedesktop.Notifications.Notify", "Messages", "0", "", "Coach", "Tempo run moved", "[]", "{}", "0"],
                   check=True, stdout=subprocess.DEVNULL)
    time.sleep(1.2)
    ui.capture(f"two-{MODE}-banner")


subprocess.run(["kscreen-doctor", f"output.{TOP}.position.0,0", f"output.{LOW}.position.0,{H}", f"output.{TOP}.priority.1", f"output.{LOW}.priority.2"], check=True)
time.sleep(4)
ui.hold_pointer()
kc = f"{ui.BUILD}/bin/shelf-keycatcher"
if not os.access(kc, os.X_OK):
    subprocess.run(["bash", f"{ui.HERE}/keycatcher/build.sh", kc], check=True, stdout=subprocess.DEVNULL)
ui.capture(f"two-{MODE}-desktop")
for cmd in ([kc, "--app-id", "zen", "--title", "Decorated"], [f"{ui.BUILD}/bin/shelf-finder"]):
    procs.append(subprocess.Popen(cmd, start_new_session=True))
ui.check("windows are up", ui.window("Decorated") and ui.window("inder", 20))
time.sleep(1.5)
for f in (popups, finder_menu, dock, genie, tile, fullscreen, screenshots, overview, switcher, banner):
    section(f)
for p in procs:
    os.killpg(p.pid, 15)
ui.finish()
