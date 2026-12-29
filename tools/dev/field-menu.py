#!/usr/bin/env python3
"""The right-click menu of one-line fields in the QML apps, with Write with Jarvis: Finder's rename, Settings' search, Spotlight; and never
in a password field. Accounts are a stand-in's.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir> SHELL_WRAP="bash $PWD/tools/dev/with-uitree.sh"
  SHOT_APP_EXITS=1 SHOT_APP_WAIT=240 SHOT_APP_CMD="python3 $PWD/tools/dev/field-menu.py light" \\
    tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build <out> light-run-menus"""
import atexit
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
UP = 103
ui.hold_pointer()


def right(x, y):
    ui.pointer("move", x - 3, y - 2, "wait", 60, "move", x, y, "wait", 80, "click", "right")
    time.sleep(0.8)


def menu(app):
    """what the open menu of a field offers"""
    return [t[2] for t in a11y.walk(a11y.app(app)) if t[1] == "menu item" and t[2] in ("Cut", "Copy", "Paste", "Write with Jarvis\u2026")]


def jarvis_has(text):
    def shown():
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_shell", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
        return any(w["title"] == "shelf-write" and text in w["texts"] for w in json.loads(json.loads(r.stdout)["data"][0]))
    return ui.wait_for(shown, 5)


def focused(app):
    """the field with the keyboard: its box in the window"""
    return next((t[4] for t in a11y.walk(a11y.app(app)) if t[1] in ("text", "entry", "editable text", "password text") and t[3].contains(a11y.Atspi.StateType.FOCUSED)), None)


def write(what, text):
    """the last row of the open menu, by keyboard"""
    ui.key(UP)
    ui.capture(f"field-{what}-{MODE}")
    ui.key(ui.RETURN, 1.5)
    ui.check(f"{what}: Write with Jarvis has the text", jarvis_has(text))
    ui.capture(f"field-{what}-jarvis-{MODE}")
    ui.key(ui.ESC, 1)


# ---- Settings' search field
s = subprocess.Popen(["shelf-settings", "--pane", "appearance"], stdout=open(f"{ui.OUT}/settings-{MODE}.log", "w"), stderr=subprocess.STDOUT)
g = ui.window("org.shelf.settings", 20)
time.sleep(2)
field = next(t[4] for t in a11y.walk(a11y.app("shelf-settings")) if t[1] in ("text", "entry", "editable text") and t[4][2] > 40)
at = g[0] + field[0] + 14, g[1] + field[1] + field[3] / 2
ui.click(*at)
ui.type_text("wallpaper")
right(*at)
ui.check("Settings: a menu", menu("shelf-settings")[-1:] == ["Write with Jarvis\u2026"], menu("shelf-settings"))
write("settings", "wallpaper")
s.terminate()
s.wait()

# ---- a password
TMP = os.environ["NETMOCK_TMP"]
mock = subprocess.Popen([sys.executable, f"{ui.HERE}/netmock/mock-accounts.py", "--ready", f"{TMP}/a.ready", "--homes", f"{TMP}/homes"])
atexit.register(mock.terminate)
ui.wait_for(lambda: os.path.exists(f"{TMP}/a.ready"), 10)
s = subprocess.Popen(["shelf-settings", "--pane", "users"], stdout=open(f"{ui.OUT}/users-{MODE}.log", "w"), stderr=subprocess.STDOUT)
g = ui.window("org.shelf.settings", 20)
time.sleep(2)
box = a11y.find("shelf-settings", "Add User\u2026")
ui.click(g[0] + box[0] + box[2] / 2, g[1] + box[1] + box[3] / 2, 1)
ui.type_text("zoe")
box = focused("shelf-settings")
right(g[0] + box[0] + 12, g[1] + box[1] + box[3] / 2)
ui.check("the name beside it: a menu", "Write with Jarvis\u2026" in menu("shelf-settings"), menu("shelf-settings"))
ui.key(ui.ESC, 0.6)
ui.check("Escape closes the menu, not the sheet", not menu("shelf-settings") and focused("shelf-settings") is not None)
for _ in range(2):
    ui.key(ui.TAB)
ui.type_text("hunter two")
box = focused("shelf-settings")
ui.check("the password field", box is not None)
if box:
    right(g[0] + box[0] + 12, g[1] + box[1] + box[3] / 2)
    ui.capture(f"field-password-{MODE}")
    ui.check("a password: no menu", not menu("shelf-settings"), menu("shelf-settings"))
s.terminate()
s.wait()

# ---- Finder's rename
names = home / "Documents"
names.mkdir(exist_ok=True)
(names / "meet results.txt").write_text("x")
f = subprocess.Popen(["shelf-finder", str(names)], stdout=open(f"{ui.OUT}/finder-{MODE}.log", "w"), stderr=subprocess.STDOUT)
g = ui.window("org.shelf.finder", 20)
time.sleep(2)
ui.type_text("meet")
ui.key(ui.RETURN, 1)
field = focused("finder")
ui.check("Finder: renaming", field is not None)
if field:
    right(g[0] + field[0] + field[2] / 2 - 20, g[1] + field[1] + min(field[3] / 2, 9))
    ui.check("Finder: a menu", "Write with Jarvis\u2026" in menu("finder"), menu("finder"))
    ui.capture(f"field-finder-{MODE}")
    ui.key(ui.ESC, 0.6)
    ui.check("Escape closes only the menu", not menu("finder") and focused("finder") is not None)
    ui.key(ui.ESC, 0.6)
    ui.check("nothing was renamed", (names / "meet results.txt").exists())
f.terminate()

# ---- Spotlight, the shell's own window
ui.shell("ShowSpotlight", "")
time.sleep(1.2)
ui.type_text("tempo")
field = focused("shelf-shell")
ui.check("Spotlight's field", field is not None)
if field:
    right(field[0] + 14, field[1] + field[3] / 2)
    ui.check("Spotlight: a menu", "Write with Jarvis\u2026" in menu("shelf-shell"), menu("shelf-shell"))
    write("spotlight", "tempo")
ui.shell("CloseAll")
for log in Path(ui.OUT).glob(f"*-{MODE}.log"):
    text = log.read_text(errors="replace")
    ui.check(f"{log.stem}: no QML errors", not any(w in text for w in ("TypeError", "ReferenceError", "Unable to assign")), text[-300:])
ui.finish()
