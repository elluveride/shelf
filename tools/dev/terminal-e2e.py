#!/usr/bin/env python3
"""Terminal's split panes and profiles in a nested session with real keys. Run like textedit-e2e.py."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"],
                  SHELF_TERMINAL_APPEARANCE=mode)
META, CTRL = 125, 29
app = subprocess.Popen(["shelf-terminal", "--workdir", str(home)])


def shells():
    return len(subprocess.run(["pgrep", "-P", str(app.pid)], capture_output=True, text=True).stdout.split())


def chord(k, *mods):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "key", k, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(1.2)


ui.hold_pointer()
g = ui.window("org.shelf.terminal")
ui.check("window", g is not None, g)
time.sleep(2)
base = shells()
ui.capture(f"terminal-{mode}")
chord(32, META)
if shells() == base:
    print("note Cmd+D went to KWin's Peek at Desktop: `shelf-firstrun` moves that to Cmd+F3")
if shells() == base:
    chord(32, META)      # the desktop back
    chord(32, CTRL, ui.SHIFT)
    ui.check("Ctrl+Shift+D splits", shells() == base + 1, shells())
ui.type_text("cd")
ui.key(ui.RETURN)
chord(32, META, ui.SHIFT)
ui.check("Cmd+Shift+D splits downwards", shells() == base + 2, shells())
ui.type_text("ls")
ui.key(ui.RETURN)
ui.capture(f"terminal-split-{mode}")
chord(17, META)
ui.check("Cmd+W closes one pane", shells() == base + 1, shells())
chord(51, META)
s = ui.window("Profiles", 5)
ui.check("Cmd+comma opens the settings", s is not None, s)
if s:
    ui.click(s[0] + 100, s[1] + 32 + 18 + 4 + 5 * 38 + 19)      # Ocean
    ui.capture(f"terminal-settings-{mode}")
    chord(1)
subprocess.run(["shelf-terminal", "--help"], stdout=subprocess.DEVNULL)
app.terminate()
app = subprocess.Popen(["shelf-terminal", "--profile", "Novel"])
time.sleep(3)
ui.capture(f"terminal-novel-{mode}")
app.terminate()
ui.finish()
