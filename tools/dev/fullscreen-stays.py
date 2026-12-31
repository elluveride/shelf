#!/usr/bin/env python3
"""Settings > Menu Bar > Automatically hide and show the menu bar: Never and On Desktop Only. Full-screen windows begin under the
bar, on two displays, for Wayland and X11 apps; games and apps that insist get the whole display. shelf-roomclient says which
sizes KWin asks of it, so a second request or a loop shows.
  tools/dev/fakeinput/build.sh; tools/dev/roomclient/build.sh
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_CMD='python3 tools/dev/fullscreen-stays.py dark [part...]' SHOT_APP_WAIT=600 SHOT_APP_EXITS=1 \\
      SHOT_KWIN_ARGS='--output-count 2 --xwayland' SHELL_WRAP='env SHELF_SESSION=1' tools/dev/kwin-shot.sh build OUT dark-run-stays
STAYS_LOCK_CMD: a full-screen client that locks the pointer (pointer-lock-game.py)."""
import configparser
import json
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
ONLY = sys.argv[2:]
W, H, BAR = 1440, 900, 28
CONF = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
assert not CONF.startswith(os.environ.get("SHELF_REAL_HOME", "/nonexistent") + "/.config"), "nested session only"
ROOM, WHOLE = [0, BAR, W, H - BAR], [0, 0, W, H]


def choose(value, wait=1.2):   # as Settings writes it; the shell follows the file
    c = configparser.ConfigParser(interpolation=None)
    c.optionxform = str
    c.read(CONF)
    if not c.has_section("MenuBar"):
        c.add_section("MenuBar")
    c.set("MenuBar", "autohide", value)
    with open(CONF + ".new", "w") as f:
        c.write(f, space_around_delimiters=False)
    os.replace(CONF + ".new", CONF)
    time.sleep(wait)


class Client:
    n = 0

    def __init__(self, kind="wayland", *more, app="org.shelf.roomclient"):
        Client.n += 1
        self.title, self.log = f"Room {Client.n}", f"{ui.OUT}/room-{MODE}-{Client.n}.log"
        env = dict(os.environ)
        if kind == "x11":
            if not ui.xwayland()[0]:
                ui.wake_xwayland()
            _, display, auth = ui.xwayland(wait=8)
            env.update(DISPLAY=display, **({"XAUTHORITY": auth} if auth else {}))
        self.p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-roomclient", kind, self.title, app, *map(str, more)], env=env,
                                  stdin=subprocess.PIPE, stdout=open(self.log, "w"), text=True)
        ui.window(self.title)
        time.sleep(1.2)

    def lines(self, what):
        return [r.split()[1:] for r in open(self.log) if r.startswith(what + " ")]

    def asked(self, state="full"):
        """the sizes it was given, repeats left out"""
        out = []
        for w, h, s in self.lines("size"):
            if s == state and (not out or out[-1] != [int(w), int(h)]):
                out.append([int(w), int(h)])
        return out

    def drawn(self):
        return [int(v) for v in self.lines("drawn")[-1]]

    def do(self, js):
        return ui.kwin_js(f'const w = workspace.windowList().find(w => w.caption === "{self.title}"); {js}')

    def geo(self):
        return json.loads(self.do("const g = w.frameGeometry; print(JSON.stringify([g.x, g.y, g.width, g.height]))"))

    def key(self, k, wait=1.2):
        self.p.stdin.write(k)
        self.p.stdin.flush()
        time.sleep(wait)

    def at(self, want, secs=4):
        return ui.wait_for(lambda: all(abs(a - b) < 1 for a, b in zip(self.geo(), want)), secs)

    def close(self):
        self.p.stdin.write("q")
        self.p.stdin.close()
        self.p.wait(5)
        time.sleep(1.2)


def bars(x=0, y=0):
    """layers of the bars that show on the display that begins at (x, y): 3 = the usual one, 8 and up = one that slid in"""
    return json.loads(ui.kwin_js('print(JSON.stringify(workspace.windowList().filter(w => !w.deleted && !w.hidden && w.resourceClass.includes("shelf-shell") '
                                 f'&& w.frameGeometry.height === {BAR} && w.frameGeometry.x === {x} && w.frameGeometry.y === {y}).map(w => w.layer)))'))


def picture(name):
    return np.asarray(Image.open(ui.capture(f"stays-{MODE}-{name}")).convert("RGB"), int)


def red(row):
    return bool((np.abs(row - [255, 0, 0]).sum(axis=-1) < 40).mean() > 0.98)


def edges(im, x, y, w, h):
    """the client's red line along [top, bottom, left, right] of this rectangle of the picture"""
    return [red(im[y, x:x + w]), red(im[y + h - 1, x:x + w]), red(im[y + 2:y + h - 2, x]), red(im[y + 2:y + h - 2, x + w - 1])]


def contrast(strip):
    """the bar's darkest or brightest pixels (its labels) on what it is made of mostly"""
    lum = lambda c: (np.where(c / 255 <= .04045, c / 255 / 12.92, ((c / 255 + .055) / 1.055) ** 2.4) @ [.2126, .7152, .0722])  # noqa: E731
    l = np.sort(lum(strip.reshape(-1, 3)))
    ground = np.median(l)
    ink = l[-20] if ground < .3 else l[20]
    return round((max(ink, ground) + .05) / (min(ink, ground) + .05), 1), round(float(np.std(np.median(strip, axis=0) @ [.3, .6, .1])), 1)


def wayland(kind="wayland"):
    c = Client(kind)
    before = c.geo()
    ways = (("green button, Ctrl+Cmd+F", lambda: c.do("w.fullScreen = true"), lambda: c.do("w.fullScreen = false")),
            ("by the app itself", lambda: c.key("f"), lambda: c.key("n")))
    for n, (name, on, off) in enumerate(ways):
        seen = len(c.asked())
        on()
        ui.check(f"{kind}, {name}: begins under the bar", c.at(ROOM), c.geo())
        time.sleep(1.2)
        new = c.asked()[min(seen, 1) if n else 0:]
        ui.check(f"{kind}, {name}: one size asked for" if kind == "wayland" else f"{kind}, {name}: ends with the right size",
                 (c.asked() == [[W, H - BAR]]) if kind == "wayland" else c.asked()[-1] == [W, H - BAR], c.asked() or new)
        im = picture(f"{kind}-{n}")
        ui.check(f"{kind}, {name}: every edge of it shows", edges(im, *ROOM) == [True] * 4, edges(im, *ROOM))
        ui.check(f"{kind}, {name}: the bar is there, the usual one", bars() == [3], bars())
        ratio, _ = contrast(im[2:BAR - 2, 0:W])
        ui.check(f"{kind}, {name}: its labels can be read", ratio >= 4.5, ratio)
        off()
        ui.check(f"{kind}, {name}: back to the old place and size", c.at(before), (before, c.geo()))
        time.sleep(1)
    for _ in range(6):
        c.do("w.fullScreen = true")
        time.sleep(0.05)
        c.do("w.fullScreen = false")
        time.sleep(0.05)
    time.sleep(1.5)
    ui.check(f"{kind}: on and off fast: back", c.at(before), (before, c.geo()))
    c.close()
    c = Client(kind, "full")
    ui.check(f"{kind}: starts in full screen", c.at(ROOM), c.geo())
    if kind == "wayland":
        ui.check("wayland: and is asked for one size only", c.asked() == [[W, H - BAR]] and c.drawn() == [W, H - BAR], (c.asked(), c.drawn()))
    c.close()


def x11():
    wayland("x11")


def setting():
    c = Client("wayland")
    x = Client("x11")
    for w in (c, x):
        w.do("w.fullScreen = true")
        time.sleep(1.2)
        for value, want in (("fullscreen", WHOLE), ("never", ROOM), ("always", WHOLE), ("desktop", ROOM), ("never", ROOM)):
            choose(value)
            ui.check(f"changed to {value} meanwhile", w.at(want), w.geo())
            shown = bars()
            ui.check(f"{value}: bar", shown == ([3] if want == ROOM else [3] if value == "fullscreen" else []), shown)
        w.do("w.fullScreen = false")
        time.sleep(1.2)
    ui.check("no more sizes than changes", len(c.asked()) <= 6, c.asked())
    c.close()
    x.close()


def insists():
    for kind in ("wayland", "x11"):
        c = Client(kind, "full", "insist", f"{W}x{H}")
        ui.check(f"{kind}: an app that insists gets the whole display", c.at(WHOLE), c.geo())
        time.sleep(1.5)
        n = len(c.lines("size"))
        time.sleep(2.5)
        ui.check(f"{kind}: and is left alone then", len(c.lines("size")) == n and n < 12, n)
        im = picture(f"insists-{kind}")
        ui.check(f"{kind}: nothing cut off", edges(im, *WHOLE) == [True] * 4, edges(im, *WHOLE))
        ui.pointer("move", 700, 40, "wait", 30, "move", 700, 0)
        time.sleep(0.9)
        ui.check(f"{kind}: its bar slides in as before", any(v >= 8 for v in bars()), bars())
        ui.move(700, 450, 1.0)
        c.close()
        c = Client(kind, "full", app="steam_app_42")
        ui.check(f"{kind}: a game has the whole display", c.at(WHOLE), c.geo())
        ui.check(f"{kind}: and was asked for nothing else", all(s == [W, H] for s in c.asked() if s != [700, 420]), c.asked())
        c.close()
    c = Client("wayland", "full", "insist", "800x600")
    ui.check("a smaller one stays under the bar, uncut", c.at([0, BAR, 800, 600]), c.geo())
    c.close()
    c = Client("wayland", "full", "slow", "900")
    time.sleep(2.5)
    ui.check("a slow one isn't taken for one that insists", c.at(ROOM), (c.geo(), c.asked()))
    c.close()


def lock():
    if not os.environ.get("STAYS_LOCK_CMD"):
        return
    game = subprocess.Popen(os.environ["STAYS_LOCK_CMD"], shell=True, start_new_session=True)
    ui.check("game is up", ui.window("Pointer Lock Test", 20) is not None)
    time.sleep(2)
    ui.check("before it holds the pointer: under the bar", ui.window("Pointer Lock Test") == ROOM, ui.window("Pointer Lock Test"))
    ui.pointer("move", 700, 300, "wait", 100, "move", 710, 310, "wait", 300, "move", 720, 320, "wait", 700, "move", 730, 330)
    ui.check("with the pointer locked: the whole display", ui.wait_for(lambda: ui.window("Pointer Lock Test") == WHOLE, 4), ui.window("Pointer Lock Test"))
    picture("game")
    os.killpg(game.pid, 15)
    game.wait()
    time.sleep(1.5)


def kscreen(*args):
    subprocess.run(["kscreen-doctor", *args], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20)
    time.sleep(2)


def second():
    """[x, y, width, height] of the second display"""
    return json.loads(ui.kwin_js('const s = workspace.screens.find(s => s.name === "Virtual-1"); print(JSON.stringify(s ? [s.geometry.x, s.geometry.y, s.geometry.width, s.geometry.height] : []))'))


def displays():
    kscreen("output.Virtual-1.enable")
    kscreen("output.Virtual-0.position.0,0", f"output.Virtual-1.position.{W},0")
    for kind in ("wayland", "x11"):
        c = Client(kind)
        for scale in (1, 1.25, 1.5, 1.75, 2):
            kscreen(f"output.Virtual-1.scale.{scale}")
            x, y, w, h = second()
            c.do(f"w.frameGeometry = {{x: {x + 60}, y: {y + 80}, width: 500, height: 300}}")
            time.sleep(1)
            before = c.geo()
            c.do("w.fullScreen = true")
            time.sleep(1.5)
            g = c.geo()
            ui.check(f"{kind} at {scale}: under the bar, the display's width", g[0] == x and abs(g[1] - y - BAR) < 0.5 / scale and abs(g[2] - w) <= 1, (g, (x, y, w, h)))
            im = picture(f"scale-{scale}-{kind}")
            k = im.shape[1] / (x + w)
            column = im[round(y * k):round((y + h) * k), round((x + w / 2) * k)]
            reds = np.flatnonzero((column[:, 0] > 150) & (column[:, 0] - column[:, 1] > 90))
            ui.check(f"{kind} at {scale}: no gap under the bar, nor at the display's end", abs(reds[0] - BAR * k) <= 1 and reds[-1] >= len(column) - 1,
                     (int(reds[0]), int(reds[-1]), len(column)))
            ui.check(f"{kind} at {scale}: the first display is as it was", bars() == [3], bars())
            c.do("w.fullScreen = false")
            time.sleep(1)
            ui.check(f"{kind} at {scale}: back", c.at(before), (before, c.geo()))
        c.close()
    kscreen("output.Virtual-1.scale.1.25")
    x, y, w, h = second()
    here, there = Client("wayland"), Client("wayland")
    here.do("w.frameGeometry = {x: 100, y: 100, width: 500, height: 300}")
    there.do(f"w.frameGeometry = {{x: {x + 60}, y: {y + 80}, width: 500, height: 300}}")
    for c in (here, there):
        c.do("w.fullScreen = true")
        time.sleep(1.5)
    ui.check("one on each display", here.at(ROOM) and there.at([x, y + BAR, w, h - BAR]), (here.geo(), there.geo()))
    picture("two")
    kscreen("output.Virtual-1.disable")
    ui.check("display gone: its window has the other one's room", there.at(ROOM, 6), there.geo())
    ui.check("the other window is as it was", here.at(ROOM), here.geo())
    kscreen("output.Virtual-1.enable")
    kscreen("output.Virtual-0.position.0,0", f"output.Virtual-1.position.{W},0")
    time.sleep(1)
    x, y, w, h = second()
    g = there.geo()
    ui.check("display back: under a bar, wherever it is", g in (ROOM, [x, y + BAR, w, h - BAR]), g)
    n = len(there.lines("size"))
    time.sleep(2)
    ui.check("no more sizes after that", len(there.lines("size")) == n, (n, there.asked()))
    kscreen("output.Virtual-0.scale.1.5")
    ui.check("scale changed meanwhile", here.at([0, BAR, 960, 572]), here.geo())
    kscreen("output.Virtual-0.scale.1")
    here.close()
    there.close()
    kscreen("output.Virtual-1.disable")


def shortcut(name):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/component/kwin", "--method",
                    "org.kde.kglobalaccel.Component.invokeShortcut", name], check=True, stdout=subprocess.DEVNULL)


def spaces():
    c = Client("wayland")
    before = c.geo()
    c.do("w.fullScreen = true")
    time.sleep(1.5)
    n = len(c.lines("size"))
    shortcut("Shelf Space Left")
    time.sleep(1.2)
    im = picture("space-desktop")
    ui.check("the desktop's bar is its own again", ui.glass("BarStays") == [] and bars() == [3], ui.glass("BarStays"))
    shortcut("Shelf Space Right")
    time.sleep(1.2)
    im = picture("space-back")
    ui.check("back in its Space: as it was", edges(im, *ROOM) == [True] * 4 and ui.glass("BarStays") != [], edges(im, *ROOM))
    shortcut("Shelf Mission Control")
    time.sleep(1.5)
    picture("mission-control")
    shortcut("Shelf Mission Control")
    time.sleep(1.5)
    im = picture("after-mission-control")
    ui.check("after Mission Control: as it was", edges(im, *ROOM) == [True] * 4, edges(im, *ROOM))
    ui.check("none of it changed its size", len(c.lines("size")) == n or c.asked() == [[W, H - BAR]], c.asked())
    # the bar works there, and the Dock stays away
    ui.click(24, 12, 0.8)
    im = picture("menu")
    ui.check("the Apple menu opens over it", not red(im[140:142, 0:1].reshape(-1, 3)) or im[100, 60].tolist() != [58, 110, 165], im[100, 60].tolist())
    ui.check("no Dock behind the menu", edges(im, *ROOM)[1], edges(im, *ROOM))
    ui.key(ui.ESC, 1.2)
    ui.check("the app is in front again", c.title in ui.active_window(), ui.active_window())
    ui.pointer("move", 720, 800, "wait", 50, "move", 720, H - 1)
    time.sleep(1.5)
    ui.check("the bottom edge: no Dock, as in full screen so far", edges(picture("bottom"), *ROOM)[1])
    ui.move(700, 450)
    c.do("w.fullScreen = false")
    ui.check("out of full screen: the old place", c.at(before), (before, c.geo()))
    c.close()


def desktop():
    """On Desktop Only: hidden on the desktop, there in full screen, and no window on another Space makes room for it"""
    choose("desktop", 2)
    ui.check("On Desktop Only: no bar on the desktop", bars() == [], bars())
    big = Client("wayland")
    big.do("w.setMaximize(true, true)")
    time.sleep(1.2)
    ui.check("a maximised window has the bar's room", big.geo()[1] == 0, big.geo())
    n, size = len(big.lines("size")), big.lines("size")[-1][:2]
    c = Client("wayland")
    c.do("w.fullScreen = true")
    ui.check("in full screen: under the bar", c.at(ROOM), c.geo())
    time.sleep(1.2)
    im = picture("desktop-only")
    ui.check("which is there", ui.wait_for(lambda: bars() == [3], 3), bars())
    ui.check("and can be read", contrast(im[2:BAR - 2, 0:W])[0] >= 4.5, contrast(im[2:BAR - 2, 0:W]))
    ui.check("nothing cut off", edges(im, *ROOM) == [True] * 4, edges(im, *ROOM))
    ui.check("the maximised one on the other Space wasn't resized", all(s[:2] == size for s in big.lines("size")[n:]), (size, big.lines("size")[n:]))
    c.do("w.fullScreen = false")
    ui.check("back on the desktop it goes again", ui.wait_for(lambda: bars() == [], 4), bars())
    ui.pointer("move", 700, 40, "wait", 30, "move", 700, 0)
    time.sleep(0.9)
    ui.check("and slides in at the edge", any(v >= 8 for v in bars()), bars())
    ui.move(700, 450, 1.0)
    c.close()
    big.close()
    choose("never", 2)
    ui.check("Never: the bar is back on the desktop", bars() == [3], bars())


def restart():
    """the shell starts anew: the window keeps its size meanwhile"""
    mine = b"XDG_RUNTIME_DIR=" + os.environ["XDG_RUNTIME_DIR"].encode()
    old = []
    for d in filter(str.isdigit, os.listdir("/proc")):
        try:
            if open(f"/proc/{d}/comm").read() == "shelf-shell\n" and mine in open(f"/proc/{d}/environ", "rb").read().split(b"\0"):
                old.append(d)
        except OSError:
            pass   # gone, or not ours to read
    ui.check("one shell", len(old) == 1, old)
    cmd = open(f"/proc/{old[0]}/cmdline").read().split("\0")[:-1]
    c = Client("wayland")
    c.do("w.fullScreen = true")
    time.sleep(1.5)
    n = len(c.asked())
    os.kill(int(old[0]), 15)
    time.sleep(1.5)
    new = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ, SHELF_SESSION="1"))
    time.sleep(10)
    ui.check("same room after the shell has started anew", c.at(ROOM) and len(c.asked()) == n, (c.geo(), c.asked()))
    ui.check("and the new bar knows it", bars() == [3] and contrast(picture("restart")[2:BAR - 2, 0:W])[0] >= 4.5, bars())
    new.terminate()
    ui.check("without a shell the window takes the display, later", c.at(WHOLE, 12), c.geo())
    c.close()


def apps():
    """Shelf's own, of which some set their size themselves"""
    pic = f"{ui.OUT}/pic.png"
    Image.new("RGB", (1600, 1000), (200, 120, 40)).save(pic)
    for cmd, name in ((["shelf-finder"], "finder"), (["shelf-quicklook", pic], "quicklook"), (["shelf-preview", pic], "preview"), (["shelf-textedit"], "textedit"),
                      (["shelf-terminal"], "terminal"), (["shelf-settings"], "settings")):
        app = subprocess.Popen([f"{ui.BUILD}/bin/{cmd[0]}", *cmd[1:]], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        find = f'const w = workspace.windowList().find(w => w.normalWindow && !w.deleted && w.resourceClass.includes("{name}")); '
        geo = lambda: json.loads(ui.kwin_js(find + "const g = w && w.frameGeometry; print(JSON.stringify(g ? [g.x, g.y, g.width, g.height] : []))") or "[]")  # noqa: E731
        ui.check(f"{name} is up", ui.wait_for(lambda: geo() != [], 15))
        time.sleep(2)
        before = geo()
        able = ui.kwin_js(find + "w.fullScreen = true; print(w.fullScreenable)")
        time.sleep(2.5)
        ui.check(f"{name}: under the bar" if able == "true" else f"{name}: can't go full screen", geo() == (ROOM if able == "true" else before), geo())
        picture(f"app-{name}")
        ui.kwin_js(find + "w.fullScreen = false")
        time.sleep(1.5)
        ui.check(f"{name}: back", geo() == before, (before, geo()))
        os.killpg(app.pid, 15)
        app.wait()
        time.sleep(1)


ui.hold_pointer()
ui.move(700, 450)
kscreen("output.Virtual-1.disable")
c = Client("wayland")
c.do("w.fullScreen = true")
ui.check("by default the window has the whole display", c.at(WHOLE), c.geo())
c.close()
choose("never", 2)
for part in (wayland, x11, setting, insists, lock, spaces, desktop, apps, displays, restart):
    if not ONLY or part.__name__ in ONLY:
        print("--", part.__name__, flush=True)
        part()
ui.finish()
