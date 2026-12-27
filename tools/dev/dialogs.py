#!/usr/bin/env python3
"""Alerts and small panels (IDEA2.0 12.3 "Windows", "Hangs, errors and system prompts"): Shelf's look in light and dark instead of Qt's,
Return and Esc, and that Return never erases anything. What Shelf doesn't have is printed as "missing" and doesn't fail.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/dialogs.py dark' SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-dialogs"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
CTRL, SHIFT, META, BACK = 29, 42, 125, 14
HOME, SRC = os.environ["HOME"], os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
assert HOME != os.environ.get("SHELF_REAL_HOME"), "nested session only"
note, picture = HOME + "/note.txt", HOME + "/picture.png"
open(note, "w").write("one\ntwo\nthree\n")
Image.new("RGB", (640, 400), (40, 90, 160)).save(picture)


def held(keys, *cmd):
    ui.pointer(*sum((["keydown", k] for k in keys), []), *cmd, *sum((["keyup", k] for k in reversed(keys)), []))
    time.sleep(1.2)


def ground(name, title):
    """the panel's own colour, near its lower left corner"""
    g = ui.window(title, 5)
    if not g:
        return None
    px = Image.open(ui.capture(f"dialog-{MODE}-{name}")).convert("RGB").getpixel((round(g[0] + 8), round(g[1] + g[3] - 24)))
    return px


def fits(px):
    return px is not None and (max(px) < 80 if MODE == "dark" else min(px) > 200)


ui.hold_pointer()
time.sleep(5)
app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-textedit", note])
ui.window("note.txt", 15)
time.sleep(1.5)
held([CTRL], "key", 38)
px = ground("select-line", "Select Line")
ui.check("Select Line has Shelf's colours", fits(px), px)
ui.type_text("2")
ui.key(ui.RETURN, 0.8)
ui.check("Return goes to the line", ui.window("Select Line", 0) is None)
ui.type_text("x")
held([CTRL], "key", 31)
ui.check("and has it selected", open(note).read() == "one\nx\nthree\n", repr(open(note).read()))
held([CTRL], "key", 38)
ui.key(ui.ESC, 0.8)
ui.check("Esc closes it", ui.window("Select Line", 0) is None)
app.kill()

app = subprocess.Popen([f"{ui.BUILD}/bin/shelf-preview", picture])
ui.window("picture.png", 15)
time.sleep(2)
held([CTRL], "key", 23)
px = ground("inspector", "Info")
ui.check("Preview's inspector has Shelf's colours", fits(px), px)
ui.key(ui.ESC, 0.8)
ui.check("Esc closes it", ui.window("Info", 0) is None)
ui.shell("OpenMenuAt", 6)            # Tools: the Apple menu is 0, the app's own 1
time.sleep(0.8)
ui.capture(f"dialog-{MODE}-tools-menu")
ui.type_text("adj")
ui.key(ui.RETURN, 1.5)
px = ground("adjust-size", "Adjust Size")
ui.check("Adjust Size has Shelf's colours", fits(px), px)
ui.key(ui.ESC, 0.8)
app.kill()

trash = HOME + "/.local/share/Trash"
for d in ("files", "info"):
    os.makedirs(f"{trash}/{d}", exist_ok=True)
open(trash + "/files/old.txt", "w").write("old")
open(trash + "/info/old.txt.trashinfo", "w").write(f"[Trash Info]\nPath={HOME}/old.txt\nDeletionDate=2026-12-26T10:00:00\n")
finder = subprocess.Popen([f"{ui.BUILD}/bin/shelf-finder", HOME])
ui.window("org.shelf.finder", 15)
time.sleep(3)
there = lambda: os.path.exists(trash + "/files/old.txt")  # noqa: E731
held([META, SHIFT], "key", BACK)
px = ground("empty-trash", "Empty Trash")
ui.check("Empty Trash asks, in Shelf's colours", fits(px), px)
ui.key(ui.RETURN, 1)
ui.check("Return doesn't erase", there() and ui.window("Empty Trash", 0) is None)
held([META, SHIFT], "key", BACK)
ui.key(ui.ESC, 1)
ui.check("nor does Esc", there() and ui.window("Empty Trash", 0) is None)
held([META, SHIFT], "key", BACK)
g = ui.window("Empty Trash", 5)
if g:
    ui.click(round(g[0] + g[2] * 0.75), round(g[1] + g[3] - 30))
ui.check("a click on Empty Trash does", ui.wait_for(lambda: not there(), 6))
finder.kill()


def source(*words):
    return any(w.lower() in open(os.path.join(p, f), errors="ignore").read().lower() for top in ("shell", "session", "apps") for p, _, fs in os.walk(f"{SRC}/{top}")
               if "/tests" not in p for f in fs if f.endswith((".qml", ".cpp", ".py")) for w in words)


for what, words in (("Low Battery alert", ("Low Battery",)), ("\u201cBackground Items Added\u201d", ("Background Items Added",)), ("colour panel of its own", ("ColorPanel",))):
    print("has it " if source(*words) else "missing", what, flush=True)
ui.finish()
