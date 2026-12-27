#!/usr/bin/env python3
"""The title of a document window, in TextEdit (KWin draws its frame) and Preview (its own): proxy icon under the pointer, Cmd+click
for the folders, a click for the popover that renames and moves; a drag still moves the window and a double-click zooms it. Files of
the nested home only.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/document-title.py dark' SHOT_APP_WAIT=200 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-title"""
import os
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
META = 125
HOME = os.environ["HOME"]
assert HOME != os.environ.get("SHELF_REAL_HOME"), "nested session only"
DOCS, DOWN = HOME + "/Documents", HOME + "/Downloads"
for p in (DOCS, DOWN):
    os.makedirs(p, exist_ok=True)

ui.hold_pointer()
time.sleep(5)


def geo(app_id):
    return list(map(round, ui.window(app_id, 15)))


def titles():
    return ui.kwin_js("print(workspace.windowList().map(w => w.caption).filter(c => c).join('|'))").split("|")


def shot(name):
    return np.asarray(Image.open(ui.capture(f"title-{MODE}-{name}")).convert("RGB")).astype(int)


def click(x, y, *held):
    ui.pointer(*sum((["keydown", k] for k in held), []), "move", x - 6, y + 40, "wait", 40, "move", x, y, "wait", 150, "click", "wait", 60, *sum((["keyup", k] for k in held), []))


def retype(name):
    """over what is in the field, all of it"""
    ui.pointer("keydown", 29, "key", 30, "keyup", 29, "wait", 80)
    ui.type_text(name)


def run(app, app_id, first, ext, tx, ty):
    """tx, ty: a point on the title, from the window's corner"""
    p = subprocess.Popen([f"{ui.BUILD}/bin/{app}", first])
    x, y, w, h = geo(app_id)
    ui.kwin_js(f"for (const w of workspace.windowList()) if (w.resourceClass.includes('{app_id}')) w.frameGeometry = {{x: 300, y: 150, width: {w}, height: {h}}}")
    time.sleep(1.5)
    x, y, w, h = geo(app_id)
    here = (x + tx, y + ty)
    band = (slice(y, y + 50), slice(x + tx - 40, x + tx + 160))
    ui.move(x + w / 2, y + h - 60)
    time.sleep(0.5)
    rest = shot(f"{app}-rest")
    ui.move(*here)
    time.sleep(0.6)
    ui.check(f"{app}: the proxy icon comes out under the pointer", np.abs(shot(f"{app}-hover")[band] - rest[band]).max(2).astype(bool).sum() > 60)
    ui.move(x + w / 2, y + h - 60)
    time.sleep(0.6)
    ui.check(f"{app}: and goes again", np.abs(shot(f"{app}-left")[band] - rest[band]).max() < 12)

    click(*here, META)
    time.sleep(0.8)
    menu = shot(f"{app}-path")
    ui.check(f"{app}: Cmd+click shows the folders", np.abs(menu[y + 50:y + 130, x + tx:x + tx + 120] - rest[y + 50:y + 130, x + tx:x + tx + 120]).max(2).astype(bool).mean() > 0.3)
    ui.check(f"{app}: and moves nothing", geo(app_id) == [x, y, w, h])
    ui.key(ui.ESC, 0.5)

    taken = DOCS + f"/taken{ext}"
    open(taken, "wb").write(b"theirs")
    click(*here)
    time.sleep(1.2)
    shot(f"{app}-popover")
    ui.type_text("taken")
    ui.key(ui.RETURN, 0.8)
    shot(f"{app}-exists")
    ui.check(f"{app}: a name that is taken is refused, both files stay", open(taken, "rb").read() == b"theirs" and os.path.exists(first))
    retype("renamed")
    ui.key(ui.RETURN, 1.2)
    now = DOCS + f"/renamed{ext}"
    ui.check(f"{app}: a free one renames", os.path.exists(now) and not os.path.exists(first), os.listdir(DOCS))
    ui.check(f"{app}: the title follows", any(t.startswith("renamed" + ext) for t in titles()), titles())

    click(*here)
    time.sleep(1.2)
    ui.type_text("discarded")
    ui.key(ui.ESC, 0.6)
    ui.check(f"{app}: Esc leaves the name", os.path.exists(now))

    # Where: the current folder, then the places
    click(*here)
    time.sleep(1.2)
    ui.pointer("key", 15, "wait", 150, "key", 57, "wait", 700)      # Tab, Space
    shot(f"{app}-where")
    ui.pointer("key", ui.DOWN, "wait", 100, "key", ui.DOWN, "wait", 100, "key", ui.RETURN, "wait", 900)
    found = [d for d in (DOWN, HOME, os.path.dirname(HOME) + "/desktop") if os.path.exists(f"{d}/renamed{ext}")]
    ui.check(f"{app}: a folder from Where moves it there", len(found) == 1 and not os.path.exists(now), found)

    ui.pointer("move", *here, "wait", 80, "down", "wait", 60, *sum((["move", here[0] + 6 * i, here[1] + 4 * i, "wait", 16] for i in range(1, 16)), []), "wait", 100, "up", "wait", 900)
    g = geo(app_id)
    ui.check(f"{app}: a drag moves the window", abs(g[0] - x - 90) <= 12 and abs(g[1] - y - 60) <= 12 and g[2:] == [w, h], g)
    ui.pointer("move", g[0] + tx, g[1] + ty, "wait", 100, "click", "wait", 90, "click", "wait", 1500)
    ui.check(f"{app}: a double-click zooms and asks nothing", geo(app_id)[2] > 1300, geo(app_id))
    ui.pointer("click", "wait", 90, "click", "wait", 1200)
    return p, found[0] + f"/renamed{ext}" if found else now


note = DOCS + "/note.txt"
open(note, "w").write("one\n")
p, at = run("shelf-textedit", "org.shelf.textedit", note, ".txt", 100, 16)
# unsaved words stay unsaved ones, in the file that was moved; one that has gone is asked about
x, y, w, h = geo("org.shelf.textedit")
os.rename(at, at + ".away")
click(x + 100, y + 16)
time.sleep(1.2)
shot("shelf-textedit-gone")
ui.check("shelf-textedit: a file that has gone is asked about, and none is made", not os.path.exists(at) and open(at + ".away").read() == "one\n")
ui.key(ui.ESC, 0.5)
p.kill()

picture = DOCS + "/picture.png"
Image.new("RGB", (640, 400), (40, 90, 160)).save(picture)
p, at = run("shelf-preview", "org.shelf.preview", picture, ".png", int(os.environ.get("PREVIEW_TITLE_X", "245")), int(os.environ.get("PREVIEW_TITLE_Y", "26")))
x, y, w, h = geo("org.shelf.preview")
ui.click(x + w / 2, y + h / 2)
ui.move(x + w / 2, y + h - 40)
clean = shot("preview-clean")
ui.pointer("keydown", 29, "key", 19, "keyup", 29, "wait", 900)      # Cmd+R turns it
edited = shot("preview-edited")
ui.check("shelf-preview: an unsaved change puts a dot into the close light", 4 <= (np.abs(edited[y:y + 40, x:x + 30] - clean[y:y + 40, x:x + 30]).max(2) > 60).sum() <= 40,
         (np.abs(edited[y:y + 40, x:x + 30] - clean[y:y + 40, x:x + 30]).max(2) > 60).sum())
ui.pointer("keydown", 29, "key", 31, "keyup", 29, "wait", 1200)     # Cmd+S
saved = shot("preview-saved")
ui.check("shelf-preview: saving takes it away", (np.abs(saved[y:y + 40, x:x + 30] - clean[y:y + 40, x:x + 30]).max(2) > 60).sum() == 0)
p.kill()
ui.finish()
