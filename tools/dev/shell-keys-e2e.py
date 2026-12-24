#!/usr/bin/env python3
"""Real keys in the nested session: Spotlight's Cmd+C, Cmd+Up and Cmd+Down on the results, and Down in the Cmd+Tab switcher
(that app's windows). Run like menu-keys.py, with "switcher" in the scenario name (only a Shelf session takes Cmd+Tab off KWin):
  SHOT_APP_CMD='python3 tools/dev/shell-keys-e2e.py dark' SHOT_APP_WAIT=200 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-switcher"""
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
CTRL, SHIFT, C, UP, DOWN, HOME, END, TAB, V = 29, 42, 46, 103, 108, 102, 107, 15, 47
assert ".cache" in os.environ["HOME"] or "/tmp" in os.environ["HOME"], "only in the harness's throwaway home"


def chord(mod, *codes, settle=0.5):
    ui.pointer("keydown", mod, "wait", 40, *[x for c in codes for x in ("key", c, "wait", 60)], "keyup", mod)
    time.sleep(settle)


def differs(a, b, box=None):
    a, b = (Image.open(p).convert("RGB") for p in (a, b))
    d = ImageChops.difference(a.crop(box) if box else a, b.crop(box) if box else b).convert("L")
    return sum(d.histogram()[25:])


paste = Path(os.environ["HOME"]) / "paste.qml"   # there is no wl-paste here: a window that pastes into its title
paste.write_text("""import QtQuick
Window { visible: true; width: 500; height: 200; title: "PASTED:" + t.text
    TextEdit { id: t; anchors.fill: parent; focus: true; text: "before" } }""")


def clipboard():
    chord(CTRL, 30, V)
    name = ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('PASTED:')) print(w.caption)")
    return name.split("PASTED:")[-1].split(" \u2014 ")[0]


# ---- Spotlight. keyd sends Cmd+C as Ctrl+C and Cmd+Up/Down as Ctrl+Home/End (without keyd KWin takes Meta+Up/Down)
ui.hold_pointer()
time.sleep(4)
pw = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(paste)], start_new_session=True)
ui.window("PASTED", 20)
time.sleep(1)


def copied(shot, mod, *walk):
    """Spotlight for "cal", the walk, Cmd+C, Esc twice; (picture before Cmd+C, picture after it, what was copied)"""
    ui.shell("ShowSpotlight", "")
    time.sleep(1)
    ui.type_text("cal")
    time.sleep(1.5)
    for k in walk:
        chord(mod, k)
    a = ui.capture(f"spotlight-{shot}-{mode}")
    chord(mod, C)
    b = ui.capture(f"spotlight-{shot}-copied-{mode}")
    ui.key(ui.ESC)
    ui.key(ui.ESC, 1)
    return a, b, clipboard()


for name, mod, up, down in (("keyd", CTRL, HOME, END),):
    first, after, one = copied(f"{name}-0", mod)
    ui.check(f"{name}: Cmd+C copies the selected result", one not in ("", "before", "cal"), one)
    ui.check(f"{name}: ...and Spotlight stays", differs(first, after) < 3000, differs(first, after))
    moved, _, two = copied(f"{name}-1-down", mod, down)
    ui.check(f"{name}: Cmd+Down goes to the next section", two not in ("", one), two)
    back, _, three = copied(f"{name}-2-up", mod, down, up)
    ui.check(f"{name}: Cmd+Up goes back", three == one, three)
pw.kill()

# ---- Cmd+Tab, Down: two "apps" (copies of the qml runner, the app id is the program's name), the one behind has two windows
bins = Path(os.environ["HOME"]) / "bin"
bins.mkdir(exist_ok=True)
runs = []
for app, spec in (("trackapp", "Track A:#8a2be2:100:120:500:360;Track B:#2e8b57:700:200:520:380"), ("otherapp", "Other:#b8860b:420:300:560:400")):
    shutil.copy("/usr/lib/qt6/bin/qml", bins / app)
    runs.append(subprocess.Popen([bins / app, f"{ui.HERE}/m3-windows.qml", "--", spec], start_new_session=True))
    ui.window(app, 20)
    time.sleep(1.5)
ui.check("the other app is in front", "otherapp" in ui.active_window(), ui.active_window())
before = ui.capture(f"switcher-0-{mode}")


def titles():
    return ui.kwin_js("print(JSON.stringify(workspace.windowList().filter(w => w.resourceClass == 'trackapp' || w.resourceClass == 'otherapp').map(w => [w.caption, w.minimized])))")


def effect():
    out = subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Effects", "--method",
                          "org.freedesktop.DBus.Properties.Get", "org.kde.kwin.Effects", "activeEffects"], capture_output=True, text=True).stdout
    return "missioncontrol" in out


def arrow(code, *mods, held=90):
    return ("keyup", ui.META, *[x for m in mods for x in ("keydown", m)], "keydown", code, "wait", held, "keyup", code,
            *[x for m in mods for x in ("keyup", m)], "keydown", ui.META)


def windows_of(n, minimized=False):
    """Cmd+Tab to the app behind, Down; then the picture. As keyd sends it: Cmd goes up while Ctrl+End stands for Cmd+Down
    (KWin keeps a real Meta+Down for tiling)"""
    ui.pointer("keydown", ui.META, "wait", 60, "key", TAB, "wait", 700, *arrow(END, CTRL), "wait", 150, "keyup", ui.META)
    time.sleep(1.5)
    return ui.capture(f"switcher-{n}-{mode}")


shot = windows_of("1-windows")
ui.check("Down opens App Exposé", effect())
ui.check("...of the app chosen, now in front", "trackapp" in ui.active_window(), ui.active_window())
im = Image.open(shot).convert("RGB")
seen = {name: sum(1 for p in im.resize((480, 300)).get_flattened_data() if max(abs(a - b) for a, b in zip(p, c)) < 24)
        for name, c in (("Track A", (0x8a, 0x2b, 0xe2)), ("Track B", (0x2e, 0x8b, 0x57)), ("Other", (0xb8, 0x86, 0x0b)))}
ui.check("both its windows, none of the other app", seen["Track A"] > 500 and seen["Track B"] > 500 and seen["Other"] < 50, seen)
ui.key(ui.ESC, 1)
ui.check("Esc closes it", not effect())
# keyboard inside: arrow, Return brings that window
front = ui.active_window()
chord(ui.META, TAB)   # to otherapp
time.sleep(0.6)
windows_of("2-again")
ui.key(106, 0.4)
ui.key(105, 0.4)
ui.capture(f"switcher-3-selected-{mode}")
ui.key(ui.RETURN, 1)
ui.check("arrow keys and Return pick a window", "Track A" in ui.active_window() and not effect(), ui.active_window())
# one minimized
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption == 'Track B') w.minimized = true")
time.sleep(1)
chord(ui.META, TAB)
time.sleep(0.6)
windows_of("4-minimized")
ui.key(DOWN, 0.4)
ui.key(DOWN, 0.4)
ui.capture(f"switcher-5-minimized-selected-{mode}")
ui.key(ui.RETURN, 1.2)
ui.check("the minimized window comes back", "Track B" in ui.active_window(), (ui.active_window(), titles()))
# a quick press of Cmd+Tab still only switches
chord(ui.META, TAB)
time.sleep(0.8)
ui.check("a quick Cmd+Tab only switches", not effect() and "otherapp" in ui.active_window(), ui.active_window())
# Right through keyd (a bare End): moves on, also when it's held for long, and lets go only with Cmd
ui.pointer("keydown", ui.META, "wait", 60, "key", TAB, "wait", 500, *arrow(HOME, held=300), "wait", 400)
ui.capture(f"switcher-6-left-{mode}")
ui.check("Left and Right through keyd don't let go", "otherapp" in ui.active_window(), ui.active_window())
ui.pointer("keyup", ui.META)
time.sleep(0.8)
ui.check("...and move the selection", "otherapp" in ui.active_window(), ui.active_window())
for r in runs:
    r.kill()
ui.finish()
