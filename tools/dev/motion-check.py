#!/usr/bin/env python3
"""Curve, duration, first movement and jumps of the shell's and KWin's animations, measured on composited frames at 200 Hz in
the nested session. Every animation is played several times and the samples are merged, so they are a few ms apart.

  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/motion-check.py dark [name...]' SHOT_APP_WAIT=600 SHOT_APP_EXITS=1 \\
    tools/dev/kwin-shot.sh build OUT dark-run-switcher -- --demo

A frame's progress is how far it is on the way from the picture before to the picture after (projection of the pixel
differences: exact for a fade, monotonic for something that moves). Printed per animation, all in ms after the call:
  start   first frame that differs (2 %)          t50, t90, end (98 %)
  jump    largest step between neighbouring samples beyond what the time between them explains (0..1)
  back    largest step backwards
SHELF_PANEL_KEEP_MS=50 in the environment makes every opening a cold one (the shell builds the panel anew).
"NAME!" plays it and turns it round halfway: progress then has to come back without a jump. Frames go to OUT/motion/."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

import dbus  # noqa: E402
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
only = sys.argv[2:] or os.environ.get("MOTION_ONLY", "").split()
W, H, REPS = 1440, 900, int(os.environ.get("MOTION_REPS", "4"))
out = Path(ui.OUT) / "motion"
out.mkdir(parents=True, exist_ok=True)
bus = dbus.SessionBus()
shot = dbus.Interface(bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2"), "org.kde.KWin.ScreenShot2")
shell = dbus.Interface(bus.get_object("org.shelf.Shell", "/Shell", introspect=False), "org.shelf.Shell")
keys = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/component/kwin", introspect=False), "org.kde.kglobalaccel.Component")


def grab(box):
    r, w = os.pipe()
    x, y, bw, bh = box
    reply = []
    # the reply comes after the pixels are written: read while waiting
    import threading
    data = bytearray()

    def pump():
        while chunk := os.read(r, 1 << 22):
            data.extend(chunk)
    t = threading.Thread(target=pump)
    t.start()
    meta = shot.CaptureArea(x, y, dbus.UInt32(bw), dbus.UInt32(bh), {"native-resolution": True}, dbus.types.UnixFd(w))
    os.close(w)
    t.join()
    os.close(r)
    a = np.frombuffer(bytes(data), np.uint8).reshape(int(meta["height"]), int(meta["stride"]) // 4, 4)[:, :int(meta["width"]), :3]
    return a if int(meta.get("format", 5)) in (16, 17, 18) else a[:, :, ::-1]


def call(method, *args):
    return lambda: getattr(shell, method)(*args, ignore_reply=True)


def kwin(name):
    return lambda: keys.invokeShortcut(name, ignore_reply=True)


def small(a):
    return a[::2, ::2].astype(np.float32).ravel()


def record(act, box, seconds, turn=None, turn_at=0.0):
    frames, turned = [], turn is None
    t0 = time.monotonic()
    act()
    while (t := time.monotonic() - t0) < seconds:
        if not turned and t >= turn_at:
            turn()
            turned = True
        f = grab(box)
        frames.append((((time.monotonic() - t0) + t) / 2, f))
    return frames


def sheet(name, frames, n=16):
    pick = frames if len(frames) <= n else [frames[round(i * (len(frames) - 1) / (n - 1))] for i in range(n)]
    h, w = pick[0][1].shape[:2]
    s = min(1, 360 / w)
    tw, th = round(w * s), round(h * s)
    im = Image.new("RGB", (4 * tw, -(-len(pick) // 4) * (th + 14)), "white")
    for k, (t, f) in enumerate(pick):
        im.paste(Image.fromarray(np.ascontiguousarray(f)).resize((tw, th)), ((k % 4) * tw, (k // 4) * (th + 14) + 14))
        ImageDraw.Draw(im).text(((k % 4) * tw + 3, (k // 4) * (th + 14) + 1), f"{t * 1000:.0f} ms", fill="black")
    im.save(out / f"{name}-{mode}.png")


AT = (0, 17, 33, 50, 67, 100, 133, 167, 200, 250, 300, 400)   # ms after the first change


def keep(name, frames, first):
    """MOTION_STRIPS=1: the frames at fixed times, to put beside a recording's (OUT/motion/strips/NAME/MS.png)"""
    if os.environ.get("MOTION_STRIPS"):
        d = out / "strips" / name
        d.mkdir(parents=True, exist_ok=True)
        for ms in AT:
            f = min(frames, key=lambda q: abs(q[0] * 1000 - first - ms))[1]
            Image.fromarray(np.ascontiguousarray(f)).save(d / f"{ms:03d}.png")


results = {}


def measure(name, act, undo, box, seconds, back_seconds=None, turn_at=None):
    """act and undo are each played REPS times; then once more, turned round at turn_at"""
    def wanted(n):
        return not only or any(n == o or n.startswith(o + "-") for o in only)
    if not wanted(name):
        return
    back_seconds = back_seconds or seconds
    grab(box)
    runs = {"open": [], "close": []}
    for _ in range(REPS):
        a = grab(box)
        opened = record(act, box, seconds)
        time.sleep(0.35)
        b = grab(box)
        closed = record(undo, box, back_seconds)
        time.sleep(0.35)
        c = grab(box)
        runs["open"].append((a, b, opened))
        runs["close"].append((b, c, closed))
    for way, list_ in runs.items():
        pts, marks = [], []
        for a, b, frames in list_:
            va, d = small(a), small(b) - small(a)
            n = float(d @ d)
            if n < 1e4 or len(frames) < 3:
                continue
            p = [(t * 1000, float((small(f) - va) @ d) / n) for t, f in frames]
            pts += p
            if not marks:
                keep(f"{name}-{way}", frames, next((t for t, x in p if x >= 0.02), 0))
            marks.append(p)
        if not marks:
            print(f"{name}-{way}: nothing changed", flush=True)
            continue

        def cross(p, v):
            return next((t for t, x in p if x >= v), float("nan"))
        med = lambda v: float(np.nanmedian([cross(p, v) for p in marks]))  # noqa: E731
        start, t50, t90, end = med(0.02), med(0.5), med(0.9), med(0.98)
        steps = [(y1 - y0, x1 - x0, x0) for p in marks for (x0, y0), (x1, y1) in zip(p, p[1:])]
        span = max(end - start, 1)
        jump = max((dy - 3.2 * dx / span, x) for dy, dx, x in steps)     # the steepest curve in use is about 3x its mean
        back = min((dy, x) for dy, dx, x in steps)
        results[f"{name}-{way}"] = dict(start=start, t50=t50, t90=t90, end=end, jump=round(max(0, jump[0]), 3), jump_at=jump[1], back=round(-min(0, back[0]), 3), runs=[[(round(t, 1), round(x, 3)) for t, x in m] for m in marks],
                                        points=sorted((round(t, 1), round(p, 4)) for t, p in pts))
        print(f"{name + '-' + way:22s} start {start:4.0f}  t50 {t50:4.0f}  t90 {t90:4.0f}  end {end:4.0f}  jump {max(0, jump[0]):.2f} @{jump[1]:.0f}  back {-min(0, back[0]):.2f}"
              f"  ({len(pts) / len(marks):.0f} frames)", flush=True)
        sheet(f"{name}-{way}", list_[0][2])
    if turn_at:
        # what the animation itself does between two samples, taken from its plain runs, is no jump
        steepest = max([(y1 - y0) / (x1 - x0) for way in runs for m in results.get(f"{name}-{way}", {}).get("runs", []) for (x0, y0), (x1, y1) in zip(m, m[1:]) if x1 - x0 > 4] + [0.001])
        a, b, _ = runs["open"][0]
        va, d = small(a), small(b) - small(a)
        n = max(float(d @ d), 1)
        worst = -9, 0
        for _ in range(REPS):
            frames = record(act, box, turn_at + back_seconds, undo, turn_at)
            p = [(t * 1000, float((small(f) - va) @ d) / n) for t, f in frames]
            here = max((abs(y1 - y0) - steepest * (x1 - x0), x0) for (x0, y0), (x1, y1) in zip(p, p[1:]))
            if here >= worst[:2]:
                worst, worst_points, worst_frames = here, p, frames
            time.sleep(0.5)
        left = float(np.abs(grab(box).astype(int) - a.astype(int)).mean())
        results[f"{name}!"] = dict(step=worst[0], at=worst[1], top=max(y for _, y in p), left=left, points=[(round(t, 1), round(y, 4)) for t, y in worst_points])
        print(f"{name + '!':22s} turned at {turn_at * 1000:.0f}: reached {max(y for _, y in p):.2f}, jump {max(0, worst[0]):.2f} @{worst[1]:.0f}, left over {left:.2f}", flush=True)
        sheet(f"{name}-turned", worst_frames)


subprocess.run("kscreen-doctor output.1.addCustomMode.%d.%d.200000.reduced; sleep 1; kscreen-doctor output.1.mode.2" % (W, H), shell=True, stdout=subprocess.DEVNULL)
time.sleep(4)
ui.hold_pointer()
ui.pointer("move", 700, 500)
for _ in range(0 if os.environ.get("SHELF_PANEL_KEEP_MS") else 2):          # everything built and in its caches once: first openings are shell-perf.sh's subject
    for m in ("ToggleControlCenter", "ToggleNotificationCenter"):
        getattr(shell, m)()
        time.sleep(0.8)
        getattr(shell, m)()
        time.sleep(0.6)
    shell.OpenMenu("apple")
    time.sleep(0.6)
    shell.CloseAll()
    time.sleep(0.6)
measure("menu", call("OpenMenu", "apple"), call("CloseAll"), (0, 0, 480, 420), 0.25, 0.35, 0.05)
# choosing an item: Return on Apple menu > the first item after About (blink, then the fade); the menu alone is in the box
def end_app(name):
    """ends the nested session's own process only: the live session may run the same app"""
    for p in Path("/proc").glob("[0-9]*"):
        try:
            if (p / "comm").read_text().strip() == name[:15] and f"XDG_RUNTIME_DIR={os.environ['XDG_RUNTIME_DIR']}\0" in (p / "environ").read_text():
                os.kill(int(p.name), 15)
        except (OSError, UnicodeDecodeError):
            pass


def choose_open():
    shell.OpenMenu("apple")
    time.sleep(0.4)
    ui.pointer("move", 90, 45, "wait", 60, "move", 92, 47)
    time.sleep(0.2)


def choose():
    """About This Mac chosen by a click: blink (highlight off, on), then the fade; frames only, no single progress"""
    if only and "choose" not in only:
        return
    choose_open()
    box = (0, 24, 300, 200)
    before = grab(box)
    frames = record(lambda: subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "click"]), box, 0.6)
    after = frames[-1][1]
    va, d = small(before), small(after) - small(before)
    n = max(float(d @ d), 1)
    pts = [(round(t * 1000), round(float((small(f) - va) @ d) / n, 3)) for t, f in frames]
    results["choose"] = dict(points=pts)
    print("menu item chosen      ", pts, flush=True)
    sheet("choose", frames, 24)
    keep("choose", frames, next((t for t, x in pts if x >= 0.02), 0))
    end_app("shelf-settings")   # About This Computer
    ui.pointer("move", 700, 500)
    time.sleep(0.8)


choose()
measure("cc", call("ToggleControlCenter"), call("ToggleControlCenter"), (960, 0, 480, 560), 0.35, 0.35, 0.06)
measure("nc", call("ToggleNotificationCenter"), call("ToggleNotificationCenter"), (960, 0, 480, 900), 0.55, 0.45, 0.1)
measure("stack", call("OpenStack", "downloads"), call("CloseAll"), (720, 300, 720, 600), 0.5, 0.35, 0.08)
measure("hud", call("ShowHud", "volume", 0.4), lambda: None, (960, 0, 480, 200), 0.3, 2.2)

notes = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications", introspect=False), "org.freedesktop.Notifications")
note = [0]


def banner():
    note[0] = notes.Notify("Messages", dbus.UInt32(0), "org.shelf.textedit", "Coach Brecht", "Tempo run moved to 6:15 AM.", dbus.Array([], "s"), dbus.Dictionary({}, "sv"), 0)


measure("banner", banner, lambda: notes.CloseNotification(dbus.UInt32(note[0]), ignore_reply=True), (960, 0, 480, 200), 0.55, 0.5)


def bounce():
    """The Dock icon of an app being launched: its height over the shelf, frame by frame"""
    if only and "bounce" not in only:
        return
    x, y = 706, 858
    ui.pointer("move", x - 6, y + 2, "wait", 50, "move", x, y)      # the Calculator, pointer already on it
    time.sleep(0.8)
    box = (x - 14, 740, 28, 140)
    base = grab(box).astype(int)
    icon = base[102:134]                                            # 32 rows out of the icon, looked for further up
    pts = []
    for t, f in record(lambda: subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "click"]), box, 2.4):
        err = [np.abs(f.astype(int)[102 - up:134 - up] - icon).mean() for up in range(0, 70)]
        pts.append((round(t * 1000), int(np.argmin(err))))
    results["bounce"] = dict(points=pts)
    print("bounce (ms, px up)    ", pts[:: max(1, len(pts) // 110)], flush=True)
    ui.quit_apps("shelf-calculator")
    ui.pointer("move", 700, 500)
    time.sleep(1)


bounce()

bins = Path(os.environ["HOME"]) / "bin"
bins.mkdir(exist_ok=True)
import shutil  # noqa: E402
for app in ("trackapp", "otherapp"):
    shutil.copy("/usr/lib/qt6/bin/qml", bins / app)
procs = [subprocess.Popen([bins / "otherapp", f"{ui.HERE}/m3-windows.qml", "--", "Other:#b8860b:620:180:560:420"], start_new_session=True)]
ui.window("otherapp", 20)
procs.append(subprocess.Popen([bins / "trackapp", f"{ui.HERE}/m3-windows.qml", "--", "Track A:#8a2be2:200:150:600:420"], start_new_session=True))
ui.window("trackapp", 20)
time.sleep(1.5)


scripts = {}


def script(code):
    """a KWin script loaded beforehand and run by one call (kwin-js.sh takes too long to time anything)"""
    if code not in scripts:
        path = Path(os.environ["HOME"]) / f"motion-{len(scripts)}.js"
        path.write_text(code)
        scripts[code] = str(path)

    def run():
        s = dbus.Interface(bus.get_object("org.kde.KWin", "/Scripting", introspect=False), "org.kde.kwin.Scripting")
        name = f"motion{time.monotonic_ns()}"
        i = s.loadScript(scripts[code], name)
        dbus.Interface(bus.get_object("org.kde.KWin", f"/Scripting/Script{i}", introspect=False), "org.kde.kwin.Script").run(ignore_reply=True)
    return run


# a window shown and hidden by F5 (its app is running, so nothing but the window's own way in and out is timed)
if not only or any(n.startswith("window") for n in only):
    (bins / "blinkapp.qml").write_text("""import QtQuick
import QtQuick.Window
QtObject {
    property Window two: Window { width: 560; height: 420; x: 440; y: 220; color: "#f4f4f4"; title: "Two"
        Rectangle { width: 120; height: 80; color: "#3060d0" }
        Shortcut { sequence: "F5"; onActivated: two.visible = false } }
    property Window one: Window { width: 220; height: 120; x: 60; y: 700; visible: true; color: "#444"; title: "One"
        Shortcut { sequence: "F5"; onActivated: two.visible = true } }
}""")
    shutil.copy("/usr/lib/qt6/bin/qml", bins / "blinkapp")
    blink = subprocess.Popen([bins / "blinkapp", bins / "blinkapp.qml"], start_new_session=True)
    ui.window("blinkapp", 20)
    time.sleep(1)
    f5 = lambda: subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "key", "63"])  # noqa: E731
    measure("window", f5, f5, (400, 180, 640, 520), 0.5, 0.35)
    blink.kill()
    time.sleep(0.5)

# a real sheet: Settings > Desktop & Dock > Hot Corners… (opened by a click, closed by Esc), and a pop-up menu above it
if not only or any(n in ("sheet", "popup") for n in only):
    settings = subprocess.Popen([f"{ui.BUILD}/bin/shelf-settings", "--pane", "desktop-dock"], start_new_session=True)
    time.sleep(3.5)
    ui.move(830, 500)
    ui.pointer("wheel", 15, 80, 8)      # to the end of the pane
    time.sleep(1)
    window = (350, 80, 740, 690)
    ui.move(1015, 729)
    measure("sheet", lambda: subprocess.Popen([*[f"{ui.BUILD}/bin/shelf-fakeinput"], "click"]),
            lambda: subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "key", "1"]), window, 0.5, 0.45, 0.1)
    if not only or "popup" in only:
        ui.click(1049, 298)
        ui.move(1000, 320, 0.4)
        ui.capture("popup-open")
        frames = record(lambda: subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "click"]), (860, 200, 230, 220), 0.6)
        sheet("popup-choose", frames, 24)
    settings.kill()
    time.sleep(0.5)

mini = "for (const w of workspace.windowList()) if (w.caption == 'Track A') { w.minimized = %s; if (!%s) workspace.activeWindow = w }"
full = (0, 0, W, H)
# without the Dock: it makes room for the tile at once, which is no jump of the window
measure("genie", script(mini % ("true", "true")), script(mini % ("false", "false")), (0, 40, W, 760), 0.75, 0.75, 0.2)
measure("mission", kwin("Shelf Mission Control"), kwin("Shelf Mission Control"), full, 0.6, 0.6, 0.12)
measure("expose", kwin("Shelf App Expose"), kwin("Shelf App Expose"), full, 0.6, 0.6, 0.12)

# the Dock: pointer in and out
dock = (300, 740, 840, 160)
fake = [f"{ui.BUILD}/bin/shelf-fakeinput"]


def pointer(*cmd):
    return lambda: subprocess.Popen([*fake, *map(str, cmd)])


measure("dock", pointer("move", 720, 860), pointer("move", 720, 500), dock, 0.4, 0.5, 0.08)
for p in procs:
    p.kill()
json.dump(results, open(out / f"motion-{mode}{os.environ.get('MOTION_TAG', '')}.json", "w"))
ui.finish()
