#!/usr/bin/env python3
"""The panels that are built on demand (shell/OnDemand.qml) and stay for good after a few times: do they still open, whole and on a
display that is there, once displays went, came back and moved, with the screens off, and opened while they are being taken down?

  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHELL_WRAP='env SHELF_DEV_INPUT=1 SHELF_PANEL_KEEP_MS=400' SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=600 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/kept-panels.py' tools/dev/kwin-shot.sh build OUT dark-run-kept"""
import json
import os
import random
import subprocess
import sys
import time

import dbus
from PIL import Image, ImageChops

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

KEEP = 0.4
PANELS = ["apps", "stack:downloads", "write:Hello", "widgets-edit", "widgets-config:weather", "forcequit", "about:org.shelf.finder", "empty-trash",
          "select", "spotlight", "cc", "nc", "menu:apple", "hud"]
bus = dbus.SessionBus()
for _ in range(60):
    if bus.name_has_owner("org.shelf.Shell"):
        break
    time.sleep(0.5)
time.sleep(3)
dev = dbus.Interface(bus.get_object("org.shelf.Shell", "/Dev", introspect=False), "org.shelf.ShellDev")
pid = lambda n: int(bus.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID(n, dbus_interface="org.freedesktop.DBus"))  # noqa: E731
SHELL, KWIN = pid("org.shelf.Shell"), pid("org.kde.KWin")
random.seed(int(os.environ.get("STRESS_SEED", "1")))
os.makedirs(os.path.join(os.environ["HOME"], "Downloads"), exist_ok=True)
for n in range(5):
    open(os.path.join(os.environ["HOME"], "Downloads", f"{n}.txt"), "w").close()


def kscreen(*what):
    subprocess.run(["kscreen-doctor", *what], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20)


def state():
    out = ui.kwin_js("print(JSON.stringify([workspace.screens.map(s => [s.geometry.x, s.geometry.y, s.geometry.width, s.geometry.height]),"
                     " workspace.windowList().filter(w => !w.deleted && w.pid === %d)"
                     ".map(w => [String(w.internalId), w.frameGeometry.x, w.frameGeometry.y, w.frameGeometry.width, w.frameGeometry.height])]))" % SHELL)
    screens, windows = json.loads(out.splitlines()[-1])
    return screens, {w[0]: w[1:] for w in windows}


def whole(g, screens):
    return g[2] > 1 and g[3] > 1 and any(g[0] >= s[0] - 1 and g[1] >= s[1] - 1 and g[0] + g[2] <= s[0] + s[2] + 1 and g[1] + g[3] <= s[1] + s[3] + 1 for s in screens)


def alive(what):
    ok = pid("org.shelf.Shell") == SHELL and pid("org.kde.KWin") == KWIN
    ui.check(f"the shell and KWin live {what}", ok)
    if not ok:
        ui.finish()
        sys.exit(1)


def each(what):
    bad = {}
    for p in PANELS:
        _, before = state()
        dev.Open(p)
        got, end = {}, time.time() + 4
        while not got and time.time() < end:
            time.sleep(0.25)
            screens, now = state()
            got = {k: g for k, g in now.items() if k not in before}
        time.sleep(0.4)
        screens, now = state()
        got = {k: g for k, g in now.items() if k not in before}
        # a panel that zooms or slides may reach over the edge: what counts is a surface on a display that is there
        if p == "hud" and not got:
            pass   # it is gone again after 1.5 s
        elif not got or not all(whole(g, screens) for g in got.values()):
            bad[p] = list(got.values())
        dev.Close()
        time.sleep(0.8 if p != "hud" else 1.9)
        left = {k: g for k, g in state()[1].items() if k in got}
        if left:
            bad[p + " (stays)"] = list(left.values())
    ui.check(f"every panel opens and closes {what}", not bad, bad or "")
    alive(what)


def looks(when):   # each panel's own part of the screen, without what blinks or tells the time
    shots = {}
    for p in ("cc", "menu:apple", "apps", "forcequit"):
        before = state()[1]
        dev.Open(p)
        time.sleep(2)
        g = next(g for k, g in state()[1].items() if k not in before)
        x, y, w, h = (round(v) for v in g)
        shots[p] = Image.open(ui.capture(f"look-{p.replace(':', '-')}-{when}")).convert("RGB").crop((x, y + 40, x + w, y + h - 120))
        dev.Close()
        time.sleep(1)
    return shots


fresh = looks("fresh")
each("the first time")
time.sleep(KEEP + 4)
before = len(dev.Windows())
for r in range(5):   # taken down and built again until it stays
    for p in PANELS:
        dev.Open(p)
        time.sleep(0.25)
        dev.Close()
        time.sleep(0.1)
    time.sleep(KEEP + 1.5)
kept = len(dev.Windows())
print(f"   windows: {before} after once, {kept} after six times", flush=True)
each("after six times")
for p, now in looks("kept").items():   # textures, glyphs and upload lists went and came back (surfacememory.cpp)
    same = now.size == fresh[p].size
    off = sum(ImageChops.difference(fresh[p], now).convert("L").histogram()[13:]) / (now.width * now.height) if same else 1   # 12: the glass shimmers
    ui.check(f"{p} looks as it did when it was new", off < 0.0005, f"{off:.3%} of its pixels differ")
for i in range(3):
    kscreen("output.Virtual-0.disable")
    time.sleep(1.5)
    each(f"with only the second display {i + 1}")
    kscreen("output.Virtual-0.enable")
    time.sleep(1)
    kscreen("output.Virtual-0.position.0,0", "output.Virtual-1.position.1440,0")
    time.sleep(1.5)
    each(f"with the first display back {i + 1}")
kscreen("output.Virtual-1.position.0,900")
time.sleep(1.5)
each("with one display below the other")
for i in range(20):   # opened just as its time runs out, or its display goes
    p = random.choice(PANELS)
    dev.Open(p)
    time.sleep(random.choice((0.02, 0.1, 0.3)))
    dev.Close()
    time.sleep(KEEP + random.uniform(-0.03, 0.03))
    if i % 4 == 0:
        kscreen("output.Virtual-0.disable")
        dev.Open(random.choice(PANELS))
        kscreen("output.Virtual-0.enable")
    dev.Open(p)
    time.sleep(random.choice((0, 0.05, 0.3)))
    dev.Close()
alive("panels opened while they were taken down")
time.sleep(3)
kscreen("output.Virtual-0.position.0,0", "output.Virtual-1.position.1440,0")
time.sleep(1.5)
each("at the end")
ui.finish()
