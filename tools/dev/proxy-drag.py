#!/usr/bin/env python3
"""The proxy icon in a document's title dragged as the file, from TextEdit (KWin's frame) and Preview (its own): Finder moves it and
the window goes on with it there, Undo in Finder too; Option copies; another program gets the file and may only read it; the Trash
refuses; unsaved words are saved first, an edit nobody saves by itself keeps the icon from being dragged.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/proxy-drag.py dark' SHOT_APP_WAIT=200 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-proxy"""
import os
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
HOME = os.environ["HOME"]
assert HOME != os.environ.get("SHELF_REAL_HOME"), "nested session only"
CTRL, ALT, R, S, Z = 29, 56, 19, 31, 44
DOCS, BOX = HOME + "/Documents", HOME + "/Box"
for d in (DOCS, BOX):
    os.makedirs(d, exist_ok=True)
FINDER, TEXT, PREVIEW = "org.shelf.finder", "org.shelf.textedit", "org.shelf.preview"


def read(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return None


def there(path, secs=6):
    return ui.wait_for(lambda: os.path.exists(path), secs)


def place(app_id, x, y, w, h):
    ui.window(app_id, 20)
    ui.kwin_js(f"for (const w of workspace.windowList()) if (w.resourceClass.includes('{app_id}')) w.frameGeometry = {{x: {x}, y: {y}, width: {w}, height: {h}}}")
    time.sleep(1.2)
    return list(map(round, ui.window(app_id, 0)))


def title(app_id):
    return ui.kwin_js(f"print(workspace.windowList().filter(w => w.resourceClass.includes('{app_id}') && w.normalWindow).map(w => w.caption).join('|'))")


def drag(icon, to, *held):
    """hover the title until the icon is out, take it, let go over `to`"""
    x, y = icon
    ui.pointer("move", x + 60, y + 3, "wait", 60, "move", x + 50, y, "wait", 500, "move", x + 4, y, "wait", 60, "move", x, y, "wait", 500)
    path = [(x + (to[0] - x) * i / 24, y + (to[1] - y) * i / 24) for i in range(1, 25)]
    ui.pointer(*sum((["keydown", k] for k in held), []), "down", "wait", 120, *sum((["move", round(a), round(b), "wait", 22] for a, b in path), []), "wait", 400)
    ui.pointer("up", "wait", 300, *sum((["keyup", k] for k in held), []))
    time.sleep(1.0)


ui.hold_pointer()
time.sleep(5)
subprocess.Popen([f"{ui.BUILD}/bin/shelf-finder", BOX])
f = place(FINDER, 700, 90, 620, 420)
in_finder = (f[0] + 420, f[1] + 260)

# ---- TextEdit
note = DOCS + "/note.txt"
with open(note, "w") as h:
    h.write("one\n")
subprocess.Popen([f"{ui.BUILD}/bin/shelf-textedit", note])
t = place(TEXT, 60, 120, 560, 380)
icon = (t[0] + 92, t[1] + 16)
ui.click(t[0] + 250, t[1] + 200)
ui.type_text("two")
drag(icon, in_finder)
ui.capture(f"proxy-{MODE}-dropped")
now = BOX + "/note.txt"
ui.check("textedit: the icon dropped in Finder moves the file", there(now) and not os.path.exists(note), [os.listdir(DOCS), os.listdir(BOX)])
ui.check("textedit: with the words that were not saved yet", b"two" in (read(now) or b""), read(now))
ui.check("textedit: the window stays where it was", list(map(round, ui.window(TEXT, 0))) == t, ui.window(TEXT, 0))
ui.click(in_finder[0], f[1] + f[3] - 25)
ui.pointer("keydown", CTRL, "key", Z, "keyup", CTRL)
ui.check("textedit: Undo in Finder brings it back", there(note) and not os.path.exists(now), [os.listdir(DOCS), os.listdir(BOX)])
time.sleep(0.6)
ui.click(t[0] + 250, t[1] + 200)
ui.type_text("three")
ui.pointer("keydown", CTRL, "key", S, "keyup", CTRL)
time.sleep(1)
ui.check("textedit: and the window went back with it", b"three" in (read(note) or b"") and os.listdir(BOX) == [], [read(note), os.listdir(BOX)])
drag(icon, in_finder)
there(now)
time.sleep(0.6)
ui.click(t[0] + 250, t[1] + 200)
ui.type_text("four")
ui.pointer("keydown", CTRL, "key", S, "keyup", CTRL)
time.sleep(1)
ui.check("textedit: saving goes on in the new folder", b"four" in (read(now) or b"") and not os.path.exists(note), [read(now), os.listdir(DOCS)])
ui.capture(f"proxy-{MODE}-followed")

# a name that is taken there: Finder asks, nothing is lost
with open(DOCS + "/other.txt", "w") as h:
    h.write("mine\n")
with open(BOX + "/other.txt", "w") as h:
    h.write("theirs\n")
ui.quit_apps("shelf-textedit")
subprocess.Popen([f"{ui.BUILD}/bin/shelf-textedit", DOCS + "/other.txt"])
t = place(TEXT, 60, 120, 560, 380)
drag(icon, in_finder)
ui.capture(f"proxy-{MODE}-taken")
ui.check("textedit: a name that is taken is asked about, both files are there", read(DOCS + "/other.txt") == b"mine\n" and read(BOX + "/other.txt") == b"theirs\n")
ui.key(ui.ESC, 1)

# the Trash
bins = [b for _, r, n, _, b in a11y.walk(a11y.app("shell")) if n.startswith("Trash") and b[2] > 0]
low = ui.kwin_js("print(workspace.windowList().filter(w => w.layer === 3 && w.frameGeometry.y > 100).map(w => w.frameGeometry.x + ' ' + w.frameGeometry.y).join('|'))").split("|")
print("dock", low, bins, flush=True)
ui.check("the Dock's Trash is found", bins and low[0])
if bins and low[0]:
    b, base = bins[-1], list(map(float, low[0].split()))
    at = (round(base[0] + b[0] + b[2] / 2), round(base[1] + b[1] + b[3] / 2))
    drag(icon, at)
    ui.capture(f"proxy-{MODE}-trash")
    ui.check("textedit: the Trash refuses it", read(DOCS + "/other.txt") == b"mine\n", at)

# another file of the same name in a second window: from the one behind nothing may be dragged that could be the other's
os.makedirs(HOME + "/Twin", exist_ok=True)
with open(HOME + "/Twin/other.txt", "w") as h:
    h.write("twin\n")
subprocess.Popen([f"{ui.BUILD}/bin/shelf-textedit", HOME + "/Twin/other.txt"])
time.sleep(3)
ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.textedit')) w.frameGeometry = w.active ? {x: 60, y: 520, width: 560, height: 300} : {x: 60, y: 120, width: 560, height: 380}")
time.sleep(1)
os.rename(BOX + "/other.txt", HOME + "/theirs.txt")
drag(icon, in_finder)
ui.check("textedit: two files of one name are never mixed up", os.listdir(BOX) == ["note.txt"] and read(HOME + "/Twin/other.txt") == b"twin\n", os.listdir(BOX))
ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.textedit') && w.frameGeometry.y > 500) w.closeWindow()")
os.rename(HOME + "/theirs.txt", BOX + "/other.txt")
time.sleep(1)
t = place(TEXT, 60, 120, 560, 380)

# another program: a window that only says what it was given
qml = HOME + "/mail.qml"
with open(qml, "w") as h:
    h.write("""import QtQuick
Window { visible: true; width: 300; height: 200; title: "mail"
  DropArea { anchors.fill: parent; onDropped: (d) => { console.log("GOT", d.urls.join(), d.supportedActions === Qt.CopyAction); d.accept(Qt.CopyAction) } } }""")
mail = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env={**os.environ, "QT_FORCE_STDERR_LOGGING": "1"})
time.sleep(3)
ui.kwin_js("for (const w of workspace.windowList()) if (w.caption === 'mail') w.frameGeometry = {x: 720, y: 540, width: 300, height: 200}")
time.sleep(1)
ui.click(t[0] + 250, t[1] + 200)
drag(icon, (870, 700))
ui.capture(f"proxy-{MODE}-mail")
mail.kill()
got = mail.communicate()[0].decode()
ui.check("textedit: another program gets the file, to read only", "GOT file://" + DOCS + "/other.txt true" in got and read(DOCS + "/other.txt") == b"mine\n", got[-300:])

# Option copies
os.remove(BOX + "/other.txt")
time.sleep(1)       # from a window behind this time
drag(icon, in_finder, ALT)
ui.capture(f"proxy-{MODE}-option")
ui.check("textedit: with Option it is copied", there(BOX + "/other.txt") and read(DOCS + "/other.txt") == b"mine\n", [os.listdir(DOCS), os.listdir(BOX)])
ui.check("textedit: and the window stays with its own", title(TEXT).startswith("other.txt"), title(TEXT))
ui.quit_apps("shelf-textedit")

# ---- Preview
picture = DOCS + "/picture.png"
Image.new("RGB", (640, 400), (40, 90, 160)).save(picture)
subprocess.Popen([f"{ui.BUILD}/bin/shelf-preview", picture])
p = place(PREVIEW, 20, 520, 1000, 370)
icon = (p[0] + int(os.environ.get("PREVIEW_TITLE_X", "233")), p[1] + 26)
ui.move(icon[0] + 20, icon[1], 0.8)
clean = np.asarray(Image.open(ui.capture(f"proxy-{MODE}-preview")).convert("RGB")).astype(int)
before = read(picture)
ui.click(p[0] + 400, p[1] + 200)
ui.pointer("keydown", CTRL, "key", R, "keyup", CTRL, "wait", 800)
drag(icon, (icon[0] + 60, icon[1] + 40))
g = list(map(round, ui.window(PREVIEW, 0)))
ui.check("preview: with an unsaved change the icon can't be taken, the window moves", read(picture) == before and g[0] > p[0] + 30, [g, p])
ui.move(g[0] + icon[0] - p[0] + 20, g[1] + 26, 0.8)
ui.capture(f"proxy-{MODE}-preview-dimmed")
ui.pointer("keydown", CTRL, "key", S, "keyup", CTRL, "wait", 1500)
p = place(PREVIEW, 20, 520, 1000, 370)
drag(icon, in_finder)
ui.check("preview: saved, the drop in Finder moves it", there(BOX + "/picture.png") and not os.path.exists(picture), [os.listdir(DOCS), os.listdir(BOX)])
moved = read(BOX + "/picture.png")
ui.click(p[0] + 400, p[1] + 200)
ui.pointer("keydown", CTRL, "key", R, "keyup", CTRL, "wait", 800, "keydown", CTRL, "key", S, "keyup", CTRL, "wait", 1500)
ui.check("preview: saving goes on in the new folder", read(BOX + "/picture.png") not in (None, moved) and not os.path.exists(picture), os.listdir(DOCS))
ui.capture(f"proxy-{MODE}-preview-followed")
ui.finish()
