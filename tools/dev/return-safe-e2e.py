#!/usr/bin/env python3
"""Return in the alerts that delete, replace or kill: nothing happens; Tab and Space on the red button does it.
  tools/dev/fakeinput/build.sh build/bin/shelf-fakeinput
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_CMD='python3 tools/dev/return-safe-e2e.py' SHOT_APP_WAIT=180 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-return"""
import os
import pwd
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

HOME = Path(os.environ["HOME"])
assert HOME.resolve() != Path(pwd.getpwuid(os.getuid()).pw_dir).resolve(), "needs the harness's throwaway HOME"
ui.hold_pointer()
SPACE = 57


def spotlight(words):
    ui.shell("ToggleSpotlight")
    time.sleep(1.2)
    ui.type_text(words)
    time.sleep(1.5)
    ui.key(ui.RETURN, 1.5)


def confirm():
    """Tab to the red button, right of Cancel, and Space"""
    ui.key(ui.TAB)
    ui.key(ui.TAB)
    ui.key(SPACE, 2)


# the Dock's Empty Trash
trash = Path(os.environ["XDG_DATA_HOME"]) / "Trash"
for d in ("files", "info"):
    (trash / d).mkdir(parents=True, exist_ok=True)
old = trash / "files/old.txt"
old.write_text("x")
(trash / "info/old.txt.trashinfo").write_text(f"[Trash Info]\nPath={HOME}/old.txt\nDeletionDate=2026-12-25T10:00:00\n")
spotlight("empty trash")
ui.capture("return-empty-trash")
ui.key(ui.RETURN, 2)
ui.check("Dock > Empty Trash: Return empties nothing", old.exists())
spotlight("empty trash")
confirm()
ui.check("Dock > Empty Trash: Tab and Space empties", not old.exists())

# Finder's Delete Immediately (Opt+Cmd+Delete)
docs = HOME / "Papers"
docs.mkdir()
(docs / "Plan.txt").write_text("plan")
f = subprocess.Popen([f"{ui.BUILD}/bin/shelf-finder", str(docs)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ui.window("org.shelf.finder", 15)
time.sleep(2)
for go in (False, True):
    ui.type_text("plan")
    time.sleep(1)
    ui.pointer("keydown", 125, "keydown", 56, "key", 14, "keyup", 56, "keyup", 125)
    time.sleep(1.5)
    if not go:
        ui.capture("return-delete")
        ui.check("Finder: the question is up", "org.shelf.finder" in ui.active_window(), ui.active_window())
        ui.key(ui.RETURN, 1.5)
        ui.check("Finder > Delete Immediately: Return deletes nothing", (docs / "Plan.txt").exists())
    else:
        confirm()
        ui.check("Finder > Delete Immediately: Tab and Space deletes", not (docs / "Plan.txt").exists())
f.terminate()
f.wait(5)

# Apple menu > Force Quit
c = subprocess.Popen([f"{ui.BUILD}/bin/shelf-calculator"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ui.window("org.shelf.calculator", 15)
time.sleep(1)
spotlight("force quit")
ui.key(ui.RETURN, 1)   # Force Quit...: asks
ui.capture("return-force-quit")
ui.key(ui.RETURN, 1.5)
ui.check("Force Quit: Return kills nothing", c.poll() is None)
ui.key(ui.RETURN, 1)
confirm()
ui.check("Force Quit: Tab and Space kills", c.poll() is not None)
if c.poll() is None:
    c.kill()
ui.finish()
