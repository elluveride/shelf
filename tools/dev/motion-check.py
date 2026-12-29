#!/usr/bin/env python3
"""Curve, duration, first movement and jumps of the shell's and KWin's animations, measured on composited frames in the
nested session, at the rate of the owner's main screen (MOTION_MHZ=239760). Every animation is played several times and the samples are merged, so they are a few ms apart.

  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/motion-check.py dark [name...]' SHOT_APP_WAIT=600 SHOT_APP_EXITS=1 \\
    tools/dev/kwin-shot.sh build OUT dark-run-switcher -- --demo

A frame's progress is how far it is on the way from the picture before to the picture after (projection of the pixel
differences: exact for a fade, monotonic for something that moves). Printed per animation, all in ms after the call:
  start   first frame that differs (2 %)          t50, t90, end (98 %)
  jump    largest step between neighbouring samples beyond what the time between them explains (0..1)
  back    largest step backwards
SHELF_PANEL_KEEP_MS=50 in the environment makes every opening a cold one (the shell builds the panel anew).
"NAME!" plays it and turns it round halfway: progress then has to come back without a jump. Frames go to OUT/motion/.

"NAME-way ~" lines hold one quantity (an edge, a size, a fade) against the curve measured on macOS (SPEC-desktop-motion.md 10-17):
  rms    of the range at the measured duration, start free per run (IDEA2.0.md 12.2: at most 2 %). Wants a quiet machine:
         with a load of 15 the shell's own frames come 15-30 ms apart and that alone is 2-4 %
  first seen at   how far it was when it first showed a change: much more than a frame's worth = the start was lost
  best   the duration that fits these frames best (12.2: within 8 ms of the measured one)
MOTION_SLOW=8, and the same number in the shell's SHELF_MOTION_SLOW, plays the shell's own animations (not KWin's) that much slower and
divides the times again. Then a machine that draws in software sees every step, too: the curve and its length without the machine's own
delays, which only a run at full speed shows:
  MOTION_SLOW=8 SHELL_WRAP="env SHELF_MOTION_SLOW=8" MOTION_ONLY="menubar ncslide ccexpand" ...
Names: menu choose cc nc stack hud banner bounce window sheet popup genie mission expose dock, and with a curve: switcher
ccexpand magnify zoom fullscreen menubar ncslide."""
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
MHZ = int(os.environ.get("MOTION_MHZ", "239760"))
FRAME = 1e6 / MHZ     # ms
SLOW = float(os.environ.get("MOTION_SLOW", "1"))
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
        if SLOW > 1:            # one per frame of the screen is enough
            time.sleep(max(0, t + FRAME * SLOW / 1000 - (time.monotonic() - t0)))
    return frames


def sheet(name, frames, n=16):
    pick = frames if len(frames) <= n else [frames[round(i * (len(frames) - 1) / (n - 1))] for i in range(n)]
    h, w = pick[0][1].shape[:2]
    s = min(1, 360 / w)
    tw, th = max(1, round(w * s)), max(8, round(h * s))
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


# --- against the measured curves -------------------------------------------------------------------------------------
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
TOKENS = json.loads((Path(__file__).resolve().parents[2] / "design/tokens.json").read_text())["motion"]


def spring(response, damping):
    """progress after t ms (critically damped or under)"""
    w = 2 * np.pi / (response * 1000)
    if damping >= 1:
        return lambda t, _d: 1 - np.exp(-w * t) * (1 + w * t)
    wd, a = w * np.sqrt(1 - damping ** 2), damping * w
    return lambda t, _d: 1 - np.exp(-a * t) * (np.cos(wd * t) + a / wd * np.sin(wd * t))


def bezier(x1, y1, x2, y2):
    s = np.linspace(0, 1, 400)
    x, y = 3 * s * (1 - s) ** 2 * x1 + 3 * s * s * (1 - s) * x2 + s ** 3, 3 * s * (1 - s) ** 2 * y1 + 3 * s * s * (1 - s) * y2 + s ** 3
    return lambda t, d: np.interp(t / d, x, y)


LINEAR = lambda t, d: np.clip(t / d, 0, 1)  # noqa: E731
OUT_CUBIC = lambda t, d: 1 - (1 - np.clip(t / d, 0, 1)) ** 3  # noqa: E731
OUT_EXPO = lambda t, d: np.where(t >= d, 1, 1.001 * (1 - 2.0 ** (-10 * np.clip(t / d, 0, 1))))  # noqa: E731
EASE_IN_OUT = bezier(0.42, 0, 0.58, 1)


def fit(runs, curve, ms):
    """rms of the range over the move itself, each run with its own start"""
    err, n = 0.0, 0
    for run in runs:
        # a sample that shows the same as the one before was taken between two frames: only when a value first shows counts
        t, y = np.array([p for k, p in enumerate(run) if k == 0 or abs(p[1] - run[k - 1][1]) > 1e-4 or k == len(run) - 1]).T
        moving = (t > np.interp(0.005, np.maximum.accumulate(y), t) - 30) & (t < t[np.argmax(y > 0.995)] + 60 if (y > 0.995).any() else True)
        t, y = t[moving], y[moving]
        first = t[np.argmax(y > 0.005)]
        best = min(float(((curve(np.maximum(t - s, 0), ms) - y) ** 2).sum()) for s in np.arange(first - 200, first + 60, 0.5))
        err, n = err + best, n + len(t)
    return (err / max(n, 1)) ** 0.5


def held(name, act, undo, box, seconds, value, there, back, reps=REPS, turn_at=None, ends=None):
    """value(frame, before, after) -> number (or None). there, back: (curve, ms) measured on macOS, None = not measured.
    For a spring, ms is the response and curve is made of it: ("spring", ms, damping)."""
    if only and name not in only:
        return
    grab(box)
    runs = {"there": [], "back": []}
    strips = {}
    for _ in range(reps):
        a = grab(box)
        go = record(act, box, seconds * SLOW)
        time.sleep(0.5)
        b = grab(box)
        ret = record(undo, box, seconds * SLOW)
        time.sleep(0.5)
        c = grab(box)
        for way, frames, x, y in (("there", go, a, b), ("back", ret, b, c)):
            lo, hi = (ends if way == "there" else ends[::-1]) if ends else (value(x, a, b), value(y, a, b))
            pts = [(t * 1000 / SLOW, value(f, a, b)) for t, f in frames]
            pts = [(t, (v - lo) / (hi - lo)) for t, v in pts if v is not None] if None not in (lo, hi) and hi != lo else []
            if len(pts) > 4:
                runs[way].append(pts)
                strips[way] = frames
    for way, want in (("there", there), ("back", back)):
        if not runs[way]:
            print(f"{name}-{way} ~: nothing changed", flush=True)
            continue
        sheet(f"{name}-{way}", strips[way], 24)
        results[f"{name}-{way}~"] = dict(runs=[[(round(t, 1), round(v, 4)) for t, v in r] for r in runs[way]])
        if want is None:
            continue
        if want[0] == "spring":
            err = lambda ms: fit(runs[way], spring(ms / 1000, want[2]), 0)  # noqa: E731,B023
        else:
            err = lambda ms: fit(runs[way], want[0], ms)  # noqa: E731,B023
        at = err(want[1])
        best = min(np.arange(max(2, want[1] - 60), want[1] + 62, 2), key=err)
        results[f"{name}-{way}~"].update(rms=at, best=int(best), want=want[1])
        ok = at <= 0.02 and abs(best - want[1]) <= 8
        rest = runs[way][0][0][1]
        first = np.median([next((v for _, v in r if abs(v - rest) > 0.004), 1) for r in runs[way]])
        results[f"{name}-{way}~"].update(first=float(first))
        ui.check(f"{name + '-' + way + ' ~':22s} rms {at * 100:4.1f} %  best {best:4.0f} ms  measured {want[1]:4.0f} ms  first seen at {first * 100:3.0f} %", ok)
    if turn_at:
        a = grab(box)
        frames = record(act, box, turn_at + seconds, undo, turn_at)
        pts = [(round(t * 1000, 1), value(f, a, a)) for t, f in frames]
        pts = [(t, v) for t, v in pts if v is not None]
        sheet(f"{name}-turned-value", frames, 24)
        results[f"{name}!~"] = dict(points=pts)
        time.sleep(0.5)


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
        steepest = max([(y1 - y0) / (x1 - x0) for way in runs for m in results.get(f"{name}-{way}", {}).get("runs", []) for (x0, y0), (x1, y1) in zip(m, m[1:]) if x1 - x0 > 0.8 * FRAME] + [0.001])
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


subprocess.run("kscreen-doctor output.1.addCustomMode.%d.%d.%d.reduced; sleep 1; kscreen-doctor output.1.mode.2" % (W, H, MHZ), shell=True, stdout=subprocess.DEVNULL)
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


SIZES = json.loads((Path(__file__).resolve().parents[2] / "design/tokens.json").read_text())["metrics"]


def width_of(d):
    if isinstance(d, dict):
        for k, v in d.items():
            if k == "bannerWidth":
                return v
            if (w := width_of(v)) is not None:
                return w
    return None


TRAVEL = (width_of(SIZES) or 344) + 16 + 11     # NotificationCenter.qml: the column's width and its distance to the edge


def shift(f, a, b):
    """how far to the right of its place the panel (what differs between a and b) stands, px"""
    global shift_for
    key = id(b)
    f, a, b = f[::3], a[::3], b[::3]
    if shift_for[0] != key:
        m = np.abs(b.astype(int) - a.astype(int)).max(2) > 6
        shift_for = key, m
    m, best = shift_for[1], None
    x0 = int(np.argmax(m.any(0)))
    full = f.shape[1] - x0 - 24          # less than that of it in the picture is too little to go by
    if np.abs(f.astype(int) - a.astype(int))[:, x0:].max() < 24:
        return None                        # off the screen: it starts further away than can be seen
    fa = np.abs(f.astype(int) - a.astype(int)).mean(2)       # where the panel isn't, there is the picture without it
    for s in list(range(0, full, 8)) + [None]:
        if s is None:
            s0 = best[1]
            tries = range(max(0, s0 - 8), min(full - 1, s0 + 9))
        else:
            tries = (s,)
        for q in tries:
            w = f.shape[1] - q
            mm = m[:, :w]
            if mm.sum() < 50:
                continue
            e = np.abs(f[:, q:].astype(int)[mm] - b[:, :w].astype(int)[mm]).sum() / 3 + fa[:, :q].sum() + fa[:, q:][~mm].sum()
            if best is None or e < best[0]:
                best = e, q
    return float(best[1])


shift_for = None, None
held("ncslide", call("ToggleNotificationCenter"), call("ToggleNotificationCenter"), (1040, 60, 400, 300), 0.6, shift,
     ("spring", 300, 1.0), ("spring", 300, 1.0), ends=(TRAVEL, 0))
switch_fade = lambda f, a, b: float((small(f) - small(a)) @ (small(b) - small(a)))  # noqa: E731
held("switcher", call("SwitcherNext"), call("SwitcherCancel"), (300, 300, 840, 300), 0.7, switch_fade, None, (EASE_IN_OUT, 240))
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

# zoom, full screen and the menu bar over a full-screen app: the window's right edge (its colour), the bar's shift
win = "for (const w of workspace.windowList()) if (w.caption == 'Track A') { workspace.activeWindow = w; %s }"


def purple(f, _a, _b):
    """the right edge of Track A (its colour) along a row nothing else crosses"""
    c = f[0].astype(int)
    hit = np.abs(c - (0x8a, 0x2b, 0xe2)).max(1) < 14
    return float(np.flatnonzero(hit)[-1]) if hit.any() else None


def turned(name, act, undo, box, seconds, at):
    """turned round at `at` s: the largest step of the edge between frames, px, beside the largest without turning"""
    if only and name not in only:
        return
    plain = [(t * 1000, purple(f, None, None)) for t, f in record(act, box, seconds)]
    time.sleep(0.5)
    record(undo, box, seconds)
    time.sleep(0.5)
    pts = [(t * 1000, purple(f, None, None)) for t, f in record(act, box, seconds + at, undo, at)]
    time.sleep(0.5)

    def fastest(p):
        p = [q for q in p if q[1] is not None]
        return max(abs(y1 - y0) / max(x1 - x0, FRAME) for (x0, y0), (x1, y1) in zip(p, p[1:]))
    results[f"{name}!~"] = dict(points=[(round(t, 1), v) for t, v in pts])
    ui.check(f"{name}! turned at {at * 1000:.0f} ms: fastest {fastest(pts):.1f} px/ms, {fastest(plain):.1f} without turning", fastest(pts) <= 1.6 * fastest(plain))


row = (0, 480, W, 2)
if not only or any(n in only for n in ("zoom", "fullscreen", "menubar")):
    zoom = script(win % "w.setMaximize(true, true)"), script(win % "w.setMaximize(false, false)")
    whole = script(win % "w.fullScreen = true"), script(win % "w.fullScreen = false")
    held("zoom", *zoom, row, 0.5, purple, (OUT_CUBIC, 280), (OUT_CUBIC, 280))
    turned("zoom", *zoom, row, 0.5, 0.09)
    held("fullscreen", *whole, row, 0.9, purple, (OUT_EXPO, 680), (OUT_EXPO, 640))
    turned("fullscreen", *whole, row, 0.9, 0.09)
    if not only or "menubar" in only:
        whole[0]()
        time.sleep(1.2)
        mouse = lambda *c: lambda: subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, c)])  # noqa: E731

        def lower(f, _a, _b):
            """the bar's lower edge: how much of the column no longer has the window's colour"""
            hit = np.abs(f[:, 0].astype(int) - (0x8a, 0x2b, 0xe2)).max(1) < 14
            return float(np.argmax(hit)) if hit.any() else None
        held("menubar", mouse("move", 700, 0), mouse("move", 700, 500), (900, 0, 2, 60), 0.9, lower, (LINEAR, 150), (LINEAR, 150))
        whole[1]()
        time.sleep(1)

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


def finder_edge(f, _a, _b):
    """left edge of the leftmost icon: the Dock grows about its middle, so it moves in step with the magnification"""
    c = f.astype(float).mean(0)
    v = c[:, 2] - c[:, 0]
    k = int(np.argmax(v > 60))
    return k - (v[k] - 60) / max(v[k] - v[k - 1], 1) if k else None


if not only or "magnify" in only:
    ui.pointer("move", 636, 500)       # the Calculator
    time.sleep(0.6)
    held("magnify", pointer("move", 636, 858), pointer("move", 636, 500), (180, 856, 190, 4), 0.5, finder_edge, (EASE_IN_OUT, 165), (EASE_IN_OUT, 150))

# a Control Center tile opening up into its module: the others fade (their part of the picture), Esc is back in one frame
if not only or "ccexpand" in only:
    shell.ToggleControlCenter()
    time.sleep(1)
    ui.capture("cc-before")
    cx, cy = map(int, os.environ.get("MOTION_CC_TILE", "1230,75").split(","))
    ui.move(cx, cy)
    held("ccexpand", pointer("click"), pointer("key", 1), (1130, 440, 300, 100), 0.6, switch_fade, ("spring", 190, 1.0), None)
    measure("ccopen", pointer("click"), pointer("key", 1), (1100, 0, 340, 620), 0.6, 0.4, 0.06)
    shell.CloseAll()
    time.sleep(0.6)
for p in procs:
    p.kill()
json.dump(results, open(out / f"motion-{mode}{os.environ.get('MOTION_TAG', '')}.json", "w"))
ui.finish()
