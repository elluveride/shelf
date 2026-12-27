#!/usr/bin/env python3
"""Option resizes from the centre, Shift keeps the proportions, a double-click on an edge moves that edge only (shelf-glass,
resizekeys.cpp), within the window's limits; without the keys a resize is KWin's. RESIZE_KIND: wayland (KWin's frame), x11, own
(the app draws its frame and asks for the resize, as Finder does). RESIZE_BARE=1 unloads shelf-glass and does the plain
resizes only, to compare them with KWin alone.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  RESIZE_KIND=x11 SHOT_KWIN_ARGS=--xwayland SHOT_APP_CMD='python3 tools/dev/resize-keys.py dark' SHOT_APP_WAIT=200 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-resize"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

BARE = bool(os.environ.get("RESIZE_BARE"))
KIND, MODE = os.environ.get("RESIZE_KIND", "wayland"), sys.argv[1] if len(sys.argv) > 1 else "dark"
ALT, SHIFT = 56, 42
MIN, MAX = (300, 200), (900, 600)          # of the app's own area
X, Y, W, H = 500, 250, 400, 300
qml = f"{ui.OUT}/resize-{KIND}.qml"
with open(qml, "w") as f:
    f.write("""import QtQuick
import QtQuick.Window
Window {
    id: win
    width: 400; height: 300; minimumWidth: %d; minimumHeight: %d; maximumWidth: %d; maximumHeight: %d
    visible: true; title: "resized"; color: "#c06030"; flags: %s
    property int steps: 0
    onWidthChanged: steps++
    Timer { interval: 100; repeat: true; running: true; property int told: -1; onTriggered: if (told !== win.steps) console.log("steps", told = win.steps) }
    Rectangle { anchors.fill: parent; anchors.margins: 12; color: "white"; radius: 8 }
    component Edge: MouseArea { property int edges; onPressed: win.startSystemResize(edges) }
    Edge { enabled: win.flags & Qt.FramelessWindowHint; edges: Qt.RightEdge; width: 6; height: parent.height; anchors.right: parent.right }
    Edge { enabled: win.flags & Qt.FramelessWindowHint; edges: Qt.LeftEdge; width: 6; height: parent.height }
    Edge { enabled: win.flags & Qt.FramelessWindowHint; edges: Qt.BottomEdge; height: 6; width: parent.width; anchors.bottom: parent.bottom }
    Edge { enabled: win.flags & Qt.FramelessWindowHint; edges: Qt.TopEdge; height: 6; width: parent.width }
    Edge { enabled: win.flags & Qt.FramelessWindowHint; edges: Qt.RightEdge | Qt.BottomEdge; width: 10; height: 10; anchors.right: parent.right; anchors.bottom: parent.bottom }
}""" % (*MIN, *MAX, "Qt.Window | Qt.FramelessWindowHint" if KIND == "own" else "Qt.Window"))

ui.hold_pointer()
time.sleep(5)
if BARE:
    subprocess.run(["busctl", "--user", "call", "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", "unloadEffect", "s", "shelf-glass"], check=True)
    loaded = subprocess.run(["busctl", "--user", "call", "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", "isEffectLoaded", "s", "shelf-glass"], check=True, capture_output=True, text=True).stdout
    ui.check("shelf-glass is unloaded", "false" in loaded, loaded.strip())
env = dict(os.environ, QT_FORCE_STDERR_LOGGING="1")
if KIND == "x11":
    ui.wake_xwayland()
    x = ui.xwayland(wait=10)
    env.update(QT_QPA_PLATFORM="xcb", DISPLAY=x[1], **({"XAUTHORITY": x[2]} if x[2] else {}))
log = open(f"{ui.OUT}/resize-{KIND}.log", "w")
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml], env=env, stdout=log, stderr=log)
assert ui.window("resized")
OUT_BY = -3 if KIND == "own" else 3        # where the edge is taken: inside its own frame, or in KWin's band outside


def put():
    ui.kwin_js(f"for (const w of workspace.windowList()) if (w.caption.includes('resized')) {{ w.setMaximize(false, false); w.frameGeometry = {{x: {X}, y: {Y}, width: {W}, height: {H}}}; workspace.activeWindow = w }}")
    assert ui.wait_for(lambda: ui.window("resized") == [X, Y, W, H], 4), ui.window("resized")
    time.sleep(0.5)                        # further clicks aren't double ones


def at(edge):
    px = {"l": X - OUT_BY, "r": X + W + OUT_BY}.get(edge[-1], X + W // 2)
    py = {"t": Y - OUT_BY, "b": Y + H + OUT_BY}.get(edge[0], Y + H // 2)
    return px, py


def steps(a, b, n=20):
    return sum((["move", a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n, "wait", 12] for i in range(1, n + 1)), [])


def drag(edge, dx, dy, *held, shot=None):
    put()
    a = at(edge)
    b = (a[0] + dx, a[1] + dy)
    ui.pointer("move", a[0] - 15, a[1] - 15, "wait", 60, "move", *a, "wait", 120, *sum((["keydown", k] for k in held), []), "wait", 40, "down", "wait", 60,
               *steps(a, b), "wait", 250)
    if shot:
        ui.capture(shot, cursor=True)
    ui.pointer("up", "wait", 40, *sum((["keyup", k] for k in held), []), "wait", 300)
    return ui.window("resized")


def near(got, want, by=1):
    return all(abs(a - b) <= by for a, b in zip(got, want))


def check(name, got, want, by=1):
    if KIND == "x11" and ("plain" in name or "KWin" in name or "without a key" in name):
        by = 20                            # KWin drops steps while the app hasn't answered the last one, the final one included
    ui.check(name, near(got, want, by), f"{got}, expected {want}")


frame = ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('resized')) print(w.frameGeometry.width - w.clientGeometry.width, w.frameGeometry.height - w.clientGeometry.height)")
TITLE = int(float(frame.split()[1]))
low, high = (MIN[0], MIN[1] + TITLE), (MAX[0], MAX[1] + TITLE)
print("frame", frame, flush=True)

check("plain, right edge", drag("r", 80, 0), [X, Y, W + 80, H])
check("plain, corner", drag("br", 60, 40), [X, Y, W + 60, H + 40])
check("plain, to the smallest", drag("r", -300, 0), [X, Y, low[0], H])
if not BARE:
    check("Option, right edge", drag("r", 60, 0, ALT, shot=f"resize-{KIND}-{MODE}-option"), [X - 60, Y, W + 120, H])
    check("Option, left edge", drag("l", -60, 0, ALT), [X - 60, Y, W + 120, H])
    check("Option, bottom edge", drag("b", 0, 40, ALT), [X, Y - 40, W, H + 80])
    check("Option, corner", drag("br", 50, 40, ALT), [X - 50, Y - 40, W + 100, H + 80])
    check("Option stops at the smallest size, still in the middle", drag("r", -190, 0, ALT), [X + (W - low[0]) / 2, Y, low[0], H])
    check("Option stops at the largest", drag("r", 400, 0, ALT), [X + (W - high[0]) / 2, Y, high[0], H])
    check("Shift, corner", drag("br", 100, 10, SHIFT, shot=f"resize-{KIND}-{MODE}-shift"), [X, Y, W + 100, H + 75])
    check("Shift, right edge", drag("r", 80, 0, SHIFT), [X, Y, W + 80, H + 60])
    s = max(low[0] / W, low[1] / H)
    check("Shift keeps the shape at the smallest", drag("br", -300, -250, SHIFT), [X, Y, W * s, H * s], 2)
    check("Shift and Option", drag("br", 40, 0, SHIFT, ALT), [X - 40, Y - 30, W + 80, H + 60])
    g = drag("t", 0, -300, ALT)
    area = [int(float(v)) for v in ui.kwin_js("const a = workspace.clientArea(KWin.MaximizeArea, workspace.activeWindow); print(a.x, a.y, a.width, a.height)").split()]
    ui.check("Option stops below the menu bar", g[1] >= area[1] and abs(g[1] + g[3] / 2 - (Y + H / 2)) <= 1, (g, area))

    # the key comes and goes while the button is down
    put()
    a = at("r")
    held = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, ["move", a[0] - 15, a[1], "wait", 60, "move", *a, "wait", 100, "down", "wait", 60, *steps(a, (a[0] + 50, a[1])), "wait", 1500,
                            "keydown", ALT, "wait", 1500, "keyup", ALT, "wait", 1500, *steps((a[0] + 50, a[1]), (a[0] + 70, a[1])), "wait", 200, "up"])])
    time.sleep(1.4)
    check("the drag begins without a key", ui.window("resized"), [X, Y, W + 50, H])
    time.sleep(1.4)
    check("Option pressed during it", ui.window("resized"), [X - 50, Y, W + 100, H])
    time.sleep(1.4)
    check("and let go", ui.window("resized"), [X, Y, W + 50, H])
    held.wait()
    time.sleep(0.4)
    check("KWin goes on alone", ui.window("resized"), [X, Y, W + 70, H])


    def double(edge, *held):
        put()
        a = at(edge)
        ui.pointer("move", a[0] - 15, a[1] - 15, "wait", 60, "move", *a, "wait", 120, *sum((["keydown", k] for k in held), []), "wait", 40, "click", "wait", 90, "click", "wait", 60,
                   *sum((["keyup", k] for k in held), []), "wait", 700)
        return ui.window("resized")


    ax, ay, aw, ah = area
    right = min(ax + aw, X + high[0])
    bottom = min(ay + ah, Y + high[1])
    check("double-click on the right edge", double("r"), [X, Y, right - X, H])
    g = double("b")
    check("on the bottom edge", g, [X, Y, W, bottom - Y])
    check("on the left edge", double("l"), [max(ax, X + W - high[0]), Y, min(X + W - ax, high[0]), H])
    check("on the top edge", double("t"), [X, ay, W, Y + H - ay])
    ui.capture(f"resize-{KIND}-{MODE}-double-top")
    check("on a corner: its two", double("br"), [X, Y, right - X, bottom - Y])
    check("one click does nothing", (put(), ui.pointer("move", *at("r"), "wait", 100, "click", "wait", 500), ui.window("resized"))[2], [X, Y, W, H])
    ui.check("the window is no longer maximized in KWin's sense", ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('resized')) print(w.maximizeMode)") in ("0", ""))

# how many steps a plain resize gives the app
log.flush()
count = lambda: int(([0] + [x.split()[-1] for x in open(log.name).read().splitlines() if " steps " in " " + x])[-1])  # noqa: E731
for name, held in (("plain", ()), ("plain", ()), ("plain", ())) if BARE else (("plain", ()), ("plain", ()), ("plain", ()), ("Option", (ALT,))):
    put()
    a = at("r")
    before = count()
    ui.pointer("move", a[0] - 15, a[1], "wait", 60, "move", *a, "wait", 100, *sum((["keydown", k] for k in held), []), "down", "wait", 60, *sum((["move", a[0] + i % 200 if i % 400 < 200 else a[0] + 200 - i % 200, a[1], "wait", 4] for i in range(1, 501)), []),
               "up", *sum((["keyup", k] for k in held), []), "wait", 400)
    print(f"steps {name}: {count() - before} in about 2 s", flush=True)
app.kill()
ui.finish()
