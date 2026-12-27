#!/usr/bin/env python3
"""The input method prototype (docs/input-method.md) in a nested KWin, never in the live session: accents in apps that aren't
Shelf's (plain Qt Quick, GTK 3), what it leaves alone (Konsole, passwords), what it costs per key and what a crash does.
Needs a build with -DSHELF_BUILD_INPUT_METHOD=ON:
  python3 tools/dev/input-method-e2e.py outer <build> <out>      starts two nested sessions, with it and without
"""
import os
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
CRASH = 70      # Scroll Lock

if sys.argv[1] == "outer":
    build, out = Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    (out / "im.log").unlink(missing_ok=True)
    desktop = out / "shelf-input-method.desktop"
    desktop.write_text(f"[Desktop Entry]\nType=Application\nName=Shelf Accents (prototype)\nX-KDE-Wayland-VirtualKeyboard=true\nExec={out}/start.sh\n")
    (out / "start.sh").write_text(f"#!/bin/sh\necho started $$ >> {out}/im.log\nSHELF_IM_LOG=1 SHELF_IM_CRASH_KEY={CRASH} exec {build}/bin/shelf-input-method 2>> {out}/im.log\n")
    (out / "start.sh").chmod(0o755)
    for name in ("without", "with"):
        env = dict(os.environ, SHOT_APP_CMD=f"UIDRIVE_BUILD={build} UIDRIVE_OUT={out} python3 {HERE}/input-method-e2e.py {name}", SHOT_APP_EXITS="1", SHOT_APP_WAIT="200")
        if name == "with":
            env["SHOT_KWINRC"] = f"[Wayland]\\nInputMethod={desktop}"
        subprocess.run([HERE / "kwin-shot.sh", build, out / f"run-{name}", f"light-run-{name}"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        print(f"== {name}")
        print((out / f"run-{name}" / f"run-light-run-{name}.log").read_text())
    took = sorted(float(x.split(": ")[1].split()[0]) for x in (out / "im.log").read_text().splitlines() if x.startswith("key "))
    if took:
        print(f"inside the input method, {len(took)} keys: median {statistics.median(took):.3f} ms, 95% {took[int(len(took) * .95)]:.3f} ms, most {took[-1]:.3f} ms")
    sys.exit()

sys.path.insert(0, str(HERE))
import uidrive as ui  # noqa: E402

home, log = Path(os.environ["HOME"]), Path(ui.OUT) / "im.log"
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
on = sys.argv[1] == "with"
E, TWO = 18, 3


def hold(k, ms=1100):
    ui.pointer("keydown", k, "wait", ms, "keyup", k)
    time.sleep(0.4)


qml = home / "plain.qml"
qml.write_text("""import QtQuick
Window { id: w; visible: true; width: 500; height: 220; title: "QT:" + t.text + "|" + p.text
    TextEdit { id: t; x: 20; y: 100; width: 400; height: 30; focus: true; font.pixelSize: 18; Keys.onTabPressed: p.forceActiveFocus() }
    TextInput { id: p; x: 20; y: 150; width: 400; height: 30; echoMode: TextInput.Password; font.pixelSize: 18 } }""")
gtk = home / "plain-gtk.py"
gtk.write_text("""import sys, time, gi
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk
w = Gtk.Window(); w.set_default_size(500, 200); e = Gtk.Entry(); w.add(e)
e.connect("changed", lambda *_: (w.set_title("GTK:" + e.get_text()), print("changed", time.monotonic() * 1000, flush=True)))
w.set_title("GTK:"); w.connect("destroy", Gtk.main_quit); w.show_all(); Gtk.main()""")


def title(kind):
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.startsWith('%s:')) print(w.caption)" % kind).split(":", 1)[-1].split(" \u2014 ")[0]


ui.hold_pointer()
time.sleep(2)
if on:
    ui.check("KWin started it", log.exists() and "started" in log.read_text())

# ---- latency, from the key to the changed text
out = open(home / "gtk.log", "w+")
g = subprocess.Popen([sys.executable, str(gtk)], stdout=out, env=dict(os.environ, GDK_BACKEND="wayland"))
at = ui.window("GTK:")
time.sleep(1)
ui.click(at[0] + 200, at[1] + 120)
sent = subprocess.run([f"{ui.BUILD}/bin/shelf-fakeinput", *(["stamp", "key", "45", "wait", "120"] * 60)], capture_output=True, text=True).stdout.split()
time.sleep(0.5)
out.seek(0)
got = [float(x.split()[1]) for x in out.read().splitlines()]
ui.check("every key arrived once", len(got) == len(sent) == 60, (len(sent), len(got)))
ms = sorted(b - float(a) for a, b in zip(sent, got))
print(f"key to text in GTK: median {statistics.median(ms):.2f} ms, 95% {ms[int(len(ms) * .95)]:.2f} ms")
if not on:
    g.terminate()
    ui.finish(crash_ok=["shelf-input-method"])
    sys.exit()

# ---- GTK
chars = title("GTK")
hold(E)
ui.capture("input-method-gtk")
ui.key(TWO)
ui.check("GTK: \u00e9", title("GTK") == chars + "\u00e9", title("GTK")[-6:])
g.terminate()
time.sleep(0.6)

# ---- plain Qt
q = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(qml)])
at = ui.window("QT:")
time.sleep(1)
ui.type_text("caf")
hold(E)
ui.capture("input-method-qt")
ui.key(106)
ui.key(106)
ui.key(ui.RETURN)
ui.check("Qt: arrows and Return", title("QT") == "caf\u00e9|", title("QT"))
hold(E)
ui.key(ui.ESC)
hold(45)
ui.check("Escape keeps the letter, x repeats", title("QT").startswith("caf\u00e9ex") and title("QT").count("x") > 4, title("QT"))
before = title("QT")
ui.key(ui.TAB)
hold(E)
ui.check("password field: repeats, no popover", title("QT").count("e") > before.count("e") + 4, title("QT"))

# ---- Konsole
typed = home / "typed"
k = subprocess.Popen(["konsole", "--nofork", "-e", "sh", "-c", f"cat > {typed}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ui.window("konsole", 15)
time.sleep(3)
hold(E)
ui.capture("input-method-konsole")
ui.key(ui.RETURN)
k.terminate()
time.sleep(1)
got = typed.read_text() if typed.exists() else ""
ui.check("Konsole: a held letter repeats", got.count("e") > 4 and not got.strip("e\n"), repr(got))

# ---- it hangs: nothing can be typed until it goes on or is killed
ui.click(at[0] + 100, at[1] + 145)
pid = int([x for x in log.read_text().splitlines() if x.startswith("started")][-1].split()[1])
a = title("QT")
os.kill(pid, 19)
ui.type_text("d")
time.sleep(1)
print("while it hangs a key", "arrives" if title("QT").count("d") > a.count("d") else "is held up")
os.kill(pid, 18)
time.sleep(0.5)
print("when it goes on the key", "arrives" if title("QT").count("d") > a.count("d") else "is lost")

# ---- a crash while typing
ui.key(CRASH)
time.sleep(0.3)
a = title("QT")
ui.type_text("b")
print("0.3 s after the crash a key", "arrives" if title("QT").count("b") > a.count("b") else "is LOST")
time.sleep(3)
starts = log.read_text().count("started")
ui.check("KWin starts it again", starts > 1, f"{starts} starts")
a = title("QT")
ui.type_text("bb")
ui.check("typing goes on after the crash", title("QT").count("b") == a.count("b") + 2, title("QT"))
hold(E)
ui.key(TWO)
ui.check("and accents work again", title("QT").count("\u00e9") == a.count("\u00e9") + 1, title("QT"))
for _ in range(12):
    ui.key(CRASH)
    time.sleep(1.2)
starts = log.read_text().count("started")
print(f"after 13 crashes: {starts} starts")
time.sleep(2)
a = title("QT")
ui.type_text("cc")
ui.check("typing works when it keeps crashing", title("QT").count("c") == a.count("c") + 2, title("QT"))
q.terminate()
ui.finish(crash_ok=["shelf-input-method"])
