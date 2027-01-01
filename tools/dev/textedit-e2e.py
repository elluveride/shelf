#!/usr/bin/env python3
"""TextEdit and the screenshot thumbnail in a nested session, with real pointer and keyboard. Run inside kwin-shot.sh:
  SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/textedit-e2e.py [light|dark]" SHOT_APP_EXITS=1 \\
  SHOT_APP_WAIT=120 tools/dev/kwin-shot.sh build <out> light-run-textedit"""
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
os.environ["PATH"] = f"{ui.BUILD}/bin:" + os.environ["PATH"]
CTRL = 29
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE")   # colours and icons as in a session


def chord(k, *mods):
    ui.pointer(*[x for m in (CTRL, *mods) for x in ("keydown", m)], "key", k, *[x for m in (*mods, CTRL) for x in ("keyup", m)])
    time.sleep(0.5)


# ---- default apps
env = dict(os.environ, XDG_CURRENT_DESKTOP="KDE")


def default(mime):
    return subprocess.run(["gio", "mime", mime], env=env, capture_output=True, text=True).stdout.split("\n")[0]


for mime, app in (("text/plain", "textedit"), ("text/x-python", "textedit"), ("application/json", "textedit"), ("image/png", "preview"), ("application/pdf", "preview")):
    ui.check(f"default for {mime}", f"org.shelf.{app}.desktop" in default(mime), default(mime))
user = Path(os.environ["XDG_CONFIG_HOME"]) / "mimeapps.list"
user.write_text("[Default Applications]\ntext/plain=org.shelf.preview.desktop\n")
ui.check("his own choice wins", "org.shelf.preview" in default("text/plain"), default("text/plain"))
user.unlink()

# ---- rich text
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
rtf = docs / "Race Plan.rtf"
rtf.write_bytes(rb"""{\rtf1\ansi\ansicpg1252{\fonttbl{\f0\fswiss Helvetica;}}{\colortbl;\red215\green0\blue21;}
\f0\fs36\b Race Plan\b0\fs24\par\par
The first mile goes out \i easy\i0 . Then settle in, and \cf1 count places\cf0  from the two mile mark.\par\par
\ul Bring:\ulnone\par spikes\par water\par an extra singlet\par}""")
before = rtf.read_bytes()
app = subprocess.Popen(["shelf-textedit", str(rtf)])
ui.hold_pointer()
g = ui.window("Race Plan.rtf")
ui.check("window", g is not None, g)
time.sleep(1)
ui.capture(f"textedit-rich-{mode}")
ui.click(g[0] + g[2] // 2, g[1] + g[3] - 60)
ui.check("looking changed nothing", rtf.read_bytes() == before)

# ---- Write with Jarvis from the menu of the selected text
chord(30)
ui.pointer("move", g[0] + 90, g[1] + 122, "wait", 80, "click", "right")
time.sleep(0.8)
ui.capture(f"textedit-menu-{mode}")
ui.key(103)
ui.key(ui.RETURN, 1.5)
ui.capture(f"textedit-jarvis-{mode}")
ui.check("Write with Jarvis comes up over TextEdit", "textedit" not in ui.active_window() or ui.window("Write with Jarvis", 1) is not None, ui.active_window())
ui.key(ui.ESC, 0.8)
ui.check("and changed nothing", rtf.read_bytes() == before)

# ---- plain text, second launch goes to the same process
txt = docs / "notes.txt"
txt.write_bytes(b"one fish\r\ntwo fish\r\nred fish\r\nblue fish\r\n")
r = subprocess.run(["shelf-textedit", str(txt)], timeout=10)
ui.check("second launch hands over", r.returncode == 0 and app.poll() is None)
g = ui.window("notes.txt")
ui.click(g[0] + 200, g[1] + g[3] - 60)
ui.check("active", "notes.txt" in ui.active_window(), ui.active_window())
ui.type_text("zebra")
ui.check("edited title", "Edited" in ui.active_window(), ui.active_window())
chord(33)            # find
ui.type_text("fish")
time.sleep(0.5)
ui.capture(f"textedit-find-{mode}")
ui.key(ui.ESC)
chord(31)            # save
ui.check("saved with its line ends", txt.read_bytes() == b"one fish\r\ntwo fish\r\nred fish\r\nblue fish\r\nzebra", txt.read_bytes())
chord(49)            # new
time.sleep(1)
ui.type_text("splits")
chord(17)            # close: the sheet
time.sleep(0.8)
ui.capture(f"textedit-sheet-{mode}")
ui.key(ui.ESC)
app.terminate()
time.sleep(1)

# ---- the shell's screenshot thumbnail: a click is Markup in Preview
shots = home / "Desktop"
X, Y = 1324, 735     # the thumbnail's centre at 1440x900, above the Dock
shutter = lambda: (ui.shell("Screenshot", 3), time.sleep(2.2))
shutter()
taken = sorted(shots.glob("*.png")) or sorted(Path(ui.OUT).parent.glob("shot-*/desktop/*.png"))
ui.capture(f"thumbnail-{mode}")
time.sleep(4)          # a capture takes a while: a fresh thumbnail for the click
shutter()
ui.click(X, Y)
print("started:", subprocess.run(["pgrep", "-a", "-f", "shelf-preview"], capture_output=True, text=True).stdout)
p = ui.window("org.shelf.preview", 12)
ui.check("a click opens Preview", p is not None, p)
time.sleep(2)
ui.check("Preview in front", "preview" in ui.active_window(), ui.active_window())
ui.capture(f"thumbnail-markup-{mode}")
ui.quit_apps("shelf-preview")
time.sleep(1)

# dragging it onto a Finder window moves the file there
finder = subprocess.Popen(["shelf-finder", str(docs)])
f = ui.window("org.shelf.finder", 12)
time.sleep(1.5)
shutter()
before = {x.name for x in docs.iterdir()}
tx, ty = f[0] + f[2] - 120, f[1] + f[3] - 60
path = [v for i in range(1, 21) for v in ("move", X + (tx - X) * i / 20, Y + (ty - Y) * i / 20, "wait", 40)]
ui.pointer("move", X, Y, "wait", 100, "down", "wait", 80, *path[:20], "wait", 300, *path[20:], "wait", 400, "up")
time.sleep(2)
new = {x.name for x in docs.iterdir()} - before
ui.check("dropped on Finder: the file is there", len(new) == 1 and next(iter(new)).endswith(".png"), new)
ui.capture(f"thumbnail-dropped-{mode}")
finder.terminate()
ui.finish()
