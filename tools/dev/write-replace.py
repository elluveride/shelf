#!/usr/bin/env python3
"""Write with Jarvis from the right-click menu of a field, with Replace: TextEdit and a search field of System Settings, real clicks and
keys, the real daemon behind the mock Messages API. What was changed or is gone meanwhile stays alone; Return only copies.
  tools/dev/write-replace.sh <build> <out> light|dark        (passwords: field-menu.py)"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ.update(PATH=f"{PREFIX}/bin:" + os.environ["PATH"], QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1")
CTRL, A, V, Z, UP = 29, 30, 47, 44, 103
BEFORE, AFTER = "Their going too the meet tomorow", "They're going to the meet tomorrow"      # what the mock makes of it


def cmd(k):
    ui.pointer("keydown", CTRL, "wait", 30, "key", k, "wait", 30, "keyup", CTRL)
    time.sleep(0.5)


def button(name, wait=0):
    """its centre on the panel, which covers the whole screen"""
    end = time.time() + wait
    while True:
        for _, _, n, _, b in a11y.walk(a11y.app("shelf-shell", 5)):
            if n == name and b[2] > 0:
                return b[0] + b[2] / 2, b[1] + b[3] / 2
        if time.time() > end:
            return None
        time.sleep(0.2)


def note(words, wait=0):
    def shown():
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_shell", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
        return any(w["title"] == "shelf-write" and any(words in t for t in w["texts"]) for w in json.loads(json.loads(r.stdout)["data"][0]))
    return ui.wait_for(shown, wait)


def field(app):
    return next((t for t in a11y.walk(a11y.app(app, 5)) if t[1] in ("text", "entry", "editable text") and t[3].contains(a11y.Atspi.StateType.FOCUSED)), None)


def document():
    return next((t for t in a11y.walk(a11y.app("textedit", 5)) if t[2] == "Document" and t[4][2] > 0), None)


def content(app):
    t = document() if app == "textedit" else field(app)
    return a11y.Atspi.Text.get_text(t[0], 0, -1) if t else None


def panel(app, x, y):
    """all of the field, right click on it, the last row of its menu, Rewrite"""
    cmd(A)
    ui.pointer("move", x - 3, y - 2, "wait", 60, "move", x, y, "wait", 80, "click", "right")
    time.sleep(0.8)
    ui.key(UP)
    ui.capture(f"write-menu-{app}-{MODE}")
    ui.key(ui.RETURN, 1.2)
    at = button("Rewrite", 5)
    ui.check(f"{app}: the panel is there", at is not None)
    return at


def written(app, x, y):
    ui.click(*panel(app, x, y), 0.2)
    time.sleep(2.5)


def start(argv, window):
    p = subprocess.Popen(argv, stdout=open(f"{ui.OUT}/{argv[0]}-{MODE}.log", "w"), stderr=subprocess.STDOUT)
    ui.window(window, 20)
    time.sleep(2)
    return p, ui.window(window)      # the first window may still move: the Dock takes its place at the same time


ui.hold_pointer()

# ---- TextEdit
text = home / "Meet.txt"
text.write_text(BEFORE + "\n")
# the menu's call goes to the shell, which may still be starting
subprocess.run(["gdbus", "wait", "--session", "--timeout", "60", "org.shelf.Shell"], check=True)
time.sleep(2)
p, g = start(["shelf-textedit", str(text)], "org.shelf.textedit")
t = document()
x, y = g[0] + t[4][0] + 60, g[1] + g[3] - t[4][3] + 14      # below its title bar, which KWin draws
ui.click(x, y)
at = panel("textedit", x, y)
ui.check("without a result there is nothing to press", button("Replace") is None and button("Copy") is None)
ui.capture(f"write-offered-{MODE}")
ui.click(*at, 0.2)
time.sleep(2.5)
ui.check("with one there is Replace beside Copy", button("Replace", 5) is not None and button("Copy") is not None)
ui.check("nothing is replaced without a click", content("textedit") == BEFORE + "\n")
ui.capture(f"write-result-{MODE}")
ui.click(*button("Replace"), 1.2)
ui.check("Replace puts the result in place and the panel goes", content("textedit") == AFTER + "\n" and button("Rewrite") is None, content("textedit"))
ui.check("TextEdit has the keyboard again", "textedit" in ui.active_window(), ui.active_window())
ui.capture(f"write-replaced-{MODE}")
cmd(Z)
ui.check("one Undo takes it back", content("textedit") == BEFORE + "\n", content("textedit"))
ui.check("the file is as it was", ui.wait_for(lambda: text.read_text() == BEFORE + "\n", 15))      # TextEdit may have autosaved in between: it does so again after Undo

written("textedit", x, y)
a11y.Atspi.EditableText.insert_text(document()[0], 0, "Oh. ", 4)
time.sleep(0.5)
changed = content("textedit")
ui.check("(the text changes meanwhile)", changed == "Oh. " + BEFORE + "\n", changed)
ui.click(*button("Replace"), 1.2)
ui.check("then nothing is replaced, and the panel says why", content("textedit") == changed and note("The text has changed meanwhile", 3) and button("Replace") is None)
ui.capture(f"write-changed-{MODE}")
ui.check("Copy is still there", button("Copy") is not None)
ui.key(ui.RETURN, 1)
ui.check("Return changes nothing", content("textedit") == changed and button("Rewrite") is None)
cmd(A)
cmd(V)
ui.check("it has copied the result", content("textedit") == AFTER, content("textedit"))
cmd(Z)

written("textedit", x, y)
p.kill()
p.wait()
time.sleep(0.5)
ui.click(*button("Replace"), 1.2)
ui.check("the app is gone: the panel says so", note("isn't there any more", 5) and button("Replace") is None)
ui.capture(f"write-gone-{MODE}")
ui.key(ui.ESC, 1)

# ---- a one-line field, Qt Quick
p, g = start(["shelf-settings", "--pane", "appearance"], "org.shelf.settings")
t = next(t for t in a11y.walk(a11y.app("shelf-settings")) if t[1] in ("text", "entry", "editable text") and t[4][2] > 40)
x, y = g[0] + t[4][0] + 14, g[1] + t[4][1] + t[4][3] / 2
ui.click(x, y)
ui.type_text("lets see")
written("shelf-settings", x, y)
ui.click(*button("Replace"), 1.2)
ui.check("a search field: replaced", content("shelf-settings") == "let's see", content("shelf-settings"))
ui.capture(f"write-search-{MODE}")
cmd(Z)
ui.check("and one Undo takes it back", content("shelf-settings") == "lets see", content("shelf-settings"))
p.terminate()
p.wait()

# ---- Spotlight closes for the panel: there is nothing to put it back into
ui.shell("ShowSpotlight", "")
time.sleep(1.2)
ui.type_text("lets see")
f = field("shelf-shell")
written("shelf-shell", f[4][0] + 14, f[4][1] + f[4][3] / 2)
ui.check("Spotlight's field is gone: no Replace, and no word about it", button("Replace") is None and button("Copy") is not None and not note("any more"))
ui.capture(f"write-spotlight-{MODE}")
ui.key(ui.ESC, 1)
for log in Path(ui.OUT).glob(f"shelf-*-{MODE}.log"):
    said = log.read_text(errors="replace")
    ui.check(f"{log.stem}: no QML errors", not any(w in said for w in ("TypeError", "ReferenceError", "Unable to assign")), said[-300:])
ui.finish()
