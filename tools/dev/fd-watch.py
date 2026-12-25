#!/usr/bin/env python3
"""Do the shell's open files grow? The shell once died of "Too many open files" after 43 minutes (9 December).
Each round uses what opens files: every panel, a search, windows that come, are minimized (thumbnail), restored and closed,
notifications with pictures, a new file on the desktop, an app installed, a monitor unplugged and plugged in, light and dark.
Counts the descriptors by kind (KWin's too where the kernel lets one look), prints a line per sample and fails when a kind keeps growing.

  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=7200 SHOT_APP_EXITS=1 SHOT_APP_CMD='python3 tools/dev/fd-watch.py [rounds]' \\
    tools/dev/kwin-shot.sh build OUT dark-run-fd
  python3 tools/dev/fd-watch.py --pid <pid>     only counts, once (reading; also for the installed shell)
"""
import collections
import json
import os
import re
import sys
import time


def kinds(pid):
    c = collections.Counter()
    for f in os.listdir(f"/proc/{pid}/fd"):
        try:
            t = os.readlink(f"/proc/{pid}/fd/{f}")
        except OSError:
            continue
        c[re.sub(r":\[?\d+\]?$", "", t).removeprefix("anon_inode:").strip("[]").split(" (deleted)")[0]
          if not t.startswith("/") else "/dmabuf" if t.startswith("/dmabuf") else "memory file" if t.startswith("/memfd") else "file"
          if not t.startswith("/dev/") else re.sub(r"\d+$", "", t)] += 1
    return c


if "--pid" in sys.argv:
    k = kinds(int(sys.argv[sys.argv.index("--pid") + 1]))
    print(sum(k.values()), dict(k.most_common()))
    sys.exit()

import subprocess  # noqa: E402
from pathlib import Path  # noqa: E402

import dbus  # noqa: E402
from PIL import Image  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

ROUNDS = int(sys.argv[1]) if len(sys.argv) > 1 else 60
bus = dbus.SessionBus()
for _ in range(60):
    if bus.name_has_owner("org.shelf.Shell"):
        break
    time.sleep(0.5)
time.sleep(5)
pid = lambda n: int(bus.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID(n, dbus_interface="org.freedesktop.DBus"))  # noqa: E731
shell = dbus.Interface(bus.get_object("org.shelf.Shell", "/Shell", introspect=False), "org.shelf.Shell")
notes = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications", introspect=False), "org.freedesktop.Notifications")
PIDS = {n: p for n, p in ((n, pid(s)) for n, s in (("shell", "org.shelf.Shell"), ("KWin", "org.kde.KWin"))) if os.access(f"/proc/{p}/fd", os.R_OK)}
home, conf = Path(os.environ["HOME"]), Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/shell.conf"
assert str(home).startswith(os.path.realpath(os.environ["UIDRIVE_OUT"])[:5]) and home != Path(f"/home/{os.environ.get('USER')}")
desk = Path(subprocess.run(["xdg-user-dir", "DESKTOP"], capture_output=True, text=True).stdout.strip() or home / "Desktop")
apps = Path(os.environ["XDG_DATA_HOME"]) / "applications"
if str(desk).startswith(str(home)):
    desk.mkdir(parents=True, exist_ok=True)
apps.mkdir(parents=True, exist_ok=True)
pic = home / "note.png"
Image.effect_noise((200, 200), 60).convert("RGB").save(pic)
qml = home / "win.qml"
qml.write_text("import QtQuick\nimport QtQuick.Window\nItem { Repeater { model: 3; Item { required property int index; Window { visible: true; width: 500; height: 380;"
               " title: 'fd ' + index; color: Qt.hsla(index / 3, 0.5, 0.6, 1) } } } }\n")


def quiet(f, *a):
    try:
        f(*a)
    except dbus.DBusException as e:
        print("  ", e.get_dbus_name(), flush=True)


def round_(i):
    for opened in (shell.ToggleSpotlight, shell.ToggleControlCenter, shell.ToggleNotificationCenter, shell.ToggleApps, lambda: shell.OpenMenuAt(0),
                   lambda: shell.OpenMenuAt(1), lambda: shell.ShowSpotlight("note" if i % 2 else "conf"), lambda: shell.ShowHud("volume", 0.4)):
        quiet(opened)
        time.sleep(0.5)
        quiet(shell.CloseAll)
        time.sleep(0.15)
    p = subprocess.Popen(["qml6", str(qml)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    for on in ("true", "false"):
        ui.kwin_js(f"for (const w of workspace.windowList()) if (w.caption.startsWith('fd ')) w.minimized = {on};")
        time.sleep(1.2)
    p.terminate()
    p.wait()
    raw = dbus.Struct((2, 2, 8, True, 8, 4, dbus.ByteArray(bytes(16))), signature="iiibiiay")
    for hints in ({"image-data": raw}, {"image-path": str(pic)}):
        notes.Notify("fd-watch", dbus.UInt32(0), "org.shelf.finder", f"Round {i}", "text", dbus.Array([], signature="s"), dbus.Dictionary(hints, signature="sv"), 400)
    if str(desk).startswith(str(home)):
        (desk / "fd-watch.txt").write_text(str(i)) if i % 2 else (desk / "fd-watch.txt").unlink(missing_ok=True)
    (apps / "fd-watch.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Fd {i}\nExec=true\nIcon=org.shelf.finder\n")
    if i % 3 == 0:
        for state in ("disable", "enable"):
            subprocess.run(["kscreen-doctor", f"output.2.{state}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(1.2)
    if i % 4 == 0:
        text = conf.read_text() if conf.exists() else ""
        text = re.sub(r"(?m)^mode=.*\n?", "", text)
        conf.write_text((text if "[Appearance]" in text else text + "\n[Appearance]\n").replace("[Appearance]\n", f"[Appearance]\nmode={'light' if i % 8 else 'dark'}\n"))
        time.sleep(1)


samples, t0 = [], time.monotonic()
every = max(1, ROUNDS // 12)
for i in range(ROUNDS + 1):
    if i % every == 0:
        time.sleep(3)
        s = {"round": i, "min": round((time.monotonic() - t0) / 60, 1), **{n: dict(kinds(p)) for n, p in PIDS.items()}}
        samples.append(s)
        print(f"round {i:4} {s['min']:6} min  " + "  ".join(f"{n} {sum(s[n].values())}" for n in PIDS), flush=True)
        Path(os.environ["UIDRIVE_OUT"], "fd-watch.json").write_text(json.dumps(samples, indent=1))
    if i < ROUNDS:
        round_(i)
# the first quarter fills caches; after that a leak shows as growth from one half to the next
half = samples[len(samples) // 4:]
a, b = half[:len(half) // 2], half[len(half) // 2:]
for n in PIDS:
    ui.check(f"{n}: the same process", os.path.exists(f"/proc/{PIDS[n]}"))
    for kind in sorted({k for s in half for k in s[n]}):
        first, last = (max(s[n].get(kind, 0) for s in part) for part in (a, b))
        if last - first >= 3 or kind in samples[-1][n] and samples[-1][n][kind] >= 40:
            print(f"  {n} {kind}: {first} -> {last}")
        ui.check(f"{n}: {kind} doesn't grow", last - first < max(3, 0.05 * ROUNDS), f"{first} -> {last}")
ui.finish()
sys.exit(bool(ui.failures))
