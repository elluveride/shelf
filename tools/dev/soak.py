#!/usr/bin/env python3
"""A long day in half an hour: do memory, open files and frame times of the shell (and KWin's memory) level off?
One round stands for ten minutes of use and rest: panels open and close, windows come, are minimized, restored and closed,
notifications with pictures, a file on the desktop, an app installed, the wallpaper changes, a monitor is unplugged and plugged
in, light and dark; then everybody rests until closed panels have given up their textures and the rare ones are gone. That takes
a minute on a real desk; SHELF_PANEL_KEEP_MS shortens it, so that 48 rounds have the turnover of eight hours.

  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  tools/dev/soak.sh <build-dir | installed prefix> <out-dir> [rounds, 96]

Prints a line per sample, writes <out-dir>/soak.json, and fails if the second half of the run still grows: the slope over it may
not come to more than GROWTH MB in eight hours."""
import json
import os
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

import dbus
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

ROUNDS = int(sys.argv[1]) if len(sys.argv) > 1 else 96
KEEP = int(os.environ["SHELF_PANEL_KEEP_MS"]) / 1000
DAY = 48   # rounds in eight hours
GROWTH = {"rss": 12, "pss": 12, "private_dirty": 12, "heap": 10, "fds": 6}   # what eight hours may add once it has settled
OUT = Path(os.environ["UIDRIVE_OUT"])
EVERY = ["spotlight", "cc", "nc", "menu:apple", "menu:File", "hud", "notify"]
RARE = ["apps", "stack:downloads", "write:Hello", "widgets-edit", "widgets-config:weather", "forcequit", "about:org.shelf.finder",
        "empty-trash", "select", "spotlight:cal", "cc:sound"]
bus = dbus.SessionBus()
for _ in range(60):
    if bus.name_has_owner("org.shelf.Shell"):
        break
    time.sleep(0.5)
time.sleep(5)
pid = lambda n: int(bus.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID(n, dbus_interface="org.freedesktop.DBus"))  # noqa: E731
dev = dbus.Interface(bus.get_object("org.shelf.Shell", "/Dev", introspect=False), "org.shelf.ShellDev")
notes = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications", introspect=False), "org.freedesktop.Notifications")
SHELL, KWIN = pid("org.shelf.Shell"), pid("org.kde.KWin")
home, conf = Path(os.environ["HOME"]), Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"
assert str(home).startswith(str(OUT.resolve())[:5]) and home != Path(f"/home/{os.environ.get('USER')}")
desk = Path(subprocess.run(["xdg-user-dir", "DESKTOP"], capture_output=True, text=True).stdout.strip() or home / "Desktop")
assert str(desk).startswith(str(OUT.resolve())), desk   # never the developer's
apps = Path(os.environ["XDG_DATA_HOME"]) / "applications"
apps.mkdir(parents=True, exist_ok=True)
PAPERS = ["golden-gate", "golden-gate-bridge-night", "golden-gate-bridge-sunset"]
pic = home / "note.png"
Image.effect_noise((200, 200), 60).convert("RGB").save(pic)
qml = home / "win.qml"
qml.write_text("import QtQuick\nimport QtQuick.Window\nItem { Repeater { model: 3; Item { required property int index; Window { visible: true; width: 500; height: 380;"
               " title: 'soak ' + index; color: Qt.hsla(index / 3, 0.5, 0.6, 1) } } } }\n")
probe = Path(os.environ.get("SHELF_FRAME_PROBE", "/nonexistent"))


def quiet(f, *a):
    try:
        return f(*a)
    except dbus.DBusException as e:
        print("  ", e.get_dbus_name(), e.get_dbus_message()[:80], flush=True)


def setting(group, key, value):
    text = conf.read_text() if conf.exists() else ""
    text = re.sub(rf"(?m)^{key}=.*\n?", "", text)
    if f"[{group}]" not in text:
        text += f"\n[{group}]\n"
    conf.write_text(text.replace(f"[{group}]\n", f"[{group}]\n{key}={value}\n"))


def screen(state):
    subprocess.run(["kscreen-doctor", f"output.2.{state}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20)


def panel(what, i):
    if what == "notify":
        raw = dbus.Struct((2, 2, 8, True, 8, 4, dbus.ByteArray(bytes(16))), signature="iiibiiay")
        hints = {"image-data": raw} if i % 2 else {"image-path": str(pic)}
        quiet(lambda: notes.Notify("soak", dbus.UInt32(0), "org.shelf.finder", f"Round {i}", "text", dbus.Array([], signature="s"),
                                   dbus.Dictionary(hints, signature="sv"), 400))
        time.sleep(1.1)
        return
    quiet(dev.Open, what)
    time.sleep(0.5)
    quiet(dev.Close)
    time.sleep(0.25)


def round_(i):
    for what in EVERY + [RARE[(3 * i + k) % len(RARE)] for k in range(3)]:
        panel(what, i)
    p = subprocess.Popen(["qml6", str(qml)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    for on in ("true", "false"):
        ui.kwin_js(f"for (const w of workspace.windowList()) if (w.caption.startsWith('soak ')) w.minimized = {on};")
        time.sleep(0.8)
    p.terminate()
    p.wait()
    (desk / "soak.txt").write_text(str(i)) if i % 2 else (desk / "soak.txt").unlink(missing_ok=True)
    if i % 6 == 0:
        (apps / "soak.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Soak {i}\nExec=true\nIcon=org.shelf.finder\n")
    if i % 3 == 0:
        setting("Desktop", "wallpaper", PAPERS[i // 3 % len(PAPERS)])
        time.sleep(1)
    if i % 4 == 0:
        screen("disable")
        time.sleep(1.2)
        screen("enable")
        time.sleep(1.2)
    if i % 6 == 0:
        setting("Appearance", "mode", "light" if i % 12 else "dark")
        time.sleep(1)
    time.sleep(KEEP + 1.5)   # what closed panels give up goes


def sample(i, marks):
    time.sleep(4)   # the trim that follows
    st = json.loads(str(dev.Stats()))
    if "PROF_OUT" in os.environ:   # a heap profiler is preloaded: it writes a dump per sample
        os.kill(SHELL, 12)
        time.sleep(4)
    roll = {k: int(v) / 1024 for k, v in re.findall(r"^(\w+):\s+(\d+) kB", Path(f"/proc/{SHELL}/smaps_rollup").read_text(), re.M)}
    kwin = int(re.search(r"^VmRSS:\s+(\d+)", Path(f"/proc/{KWIN}/status").read_text(), re.M)[1]) / 1024
    names = [Path(f"/proc/{SHELL}/task/{t}/comm").read_text().strip() for t in os.listdir(f"/proc/{SHELL}/task")]
    late = runs = n = 0
    p95 = []
    if probe.exists():
        with open(probe) as f:
            f.seek(marks["probe"])
            for line in f:
                r = {k: float(v) for k, v in re.findall(r"(\w+)=([\d.]+)", line)}
                if r.get("frames", 0) >= 5:
                    runs, n, late = runs + 1, n + r["frames"], late + r.get("late", 0)
                    p95.append(r["p95"])
            marks["probe"] = f.tell()
    return {"round": i, "rss": roll["Rss"], "pss": roll["Pss"], "private_dirty": roll["Private_Dirty"], "swap": roll["Swap"],
            "heap": (st["used"] + st["mmapped"]) / 1048576, "heap_free": st["free"] / 1048576, "objects": st["objects"], "items": st["items"],
            "fds": len(os.listdir(f"/proc/{SHELL}/fd")), "render_threads": names.count("QSGRenderThread"), "threads": len(names), "kwin_rss": kwin,
            "p95": statistics.median(p95) if p95 else None, "late_pct": round(100 * late / n, 2) if n else None}


def slope(xs, ys):   # Theil-Sen: one odd sample doesn't tilt it
    return statistics.median((ys[b] - ys[a]) / (xs[b] - xs[a]) for a in range(len(xs)) for b in range(a + 1, len(xs)))


samples, marks, t0 = [], {"probe": 0}, time.monotonic()
every = max(1, ROUNDS // 24)
for i in range(ROUNDS + 1):
    if i % every == 0:
        s = sample(i, marks)
        samples.append(s)
        print(f"round {i:4} = {i / 6:5.1f} h ({(time.monotonic() - t0) / 60:4.0f} min) " +
              " ".join(f"{k} {s[k]:.1f}" if isinstance(s[k], float) else f"{k} {s[k]}" for k in s if k != "round"), flush=True)
        (OUT / "soak.json").write_text(json.dumps(samples, indent=1))
    if i < ROUNDS:
        round_(i)
ui.check("the same shell to the end", pid("org.shelf.Shell") == SHELL)
ui.check("the same KWin to the end", pid("org.kde.KWin") == KWIN)
half = samples[len(samples) // 2:]
for k, most in GROWTH.items():
    grows = slope([s["round"] for s in half], [s[k] for s in half]) * DAY
    ui.check(f"{k} levels off", grows <= most, f"{half[0][k]:.0f} -> {half[-1][k]:.0f}, {grows:+.1f} in eight hours")
timed = [s["p95"] for s in samples if s["p95"]]
if len(timed) >= 6:
    a, b = statistics.median(timed[:len(timed) // 3]), statistics.median(timed[-(len(timed) // 3):])
    ui.check("frame times stay", b <= a * 1.1 + 0.5, f"p95 {a:.1f} -> {b:.1f} ms")
print(f"KWin RSS {samples[0]['kwin_rss']:.0f} -> {half[0]['kwin_rss']:.0f} (half) -> {samples[-1]['kwin_rss']:.0f} MB")
ui.finish()
sys.exit(bool(ui.failures))
