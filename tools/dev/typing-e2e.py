#!/usr/bin/env python3
"""Typing as on a Mac with real keys, in a nested session: TextEdit, a System Settings field, Finder's rename, Spotlight and (where
nothing of it may happen) Terminal. Needs an English Hunspell dictionary; DICPATH names one that isn't installed.
  DICPATH=<dir with en_US.aff> SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/typing-e2e.py [light|dark]" \
  SHOT_APP_EXITS=1 SHOT_APP_WAIT=300 tools/dev/kwin-shot.sh build <out> light-run-typing
Physical Ctrl is sent as keyd sends it to Shelf's apps, as Ctrl+Alt+Cmd (keyd/apps.conf)."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ["PATH"] = f"{ui.BUILD}/bin:" + os.environ["PATH"]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1")
CTRL, SHIFT, ALT, META = 29, 42, 56, 125
E, TWO, QUOTE = 18, 3, 40


def chord(k, *mods, settle=0.4):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "wait", 30, "key", k, "wait", 30, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(settle)


def cmd(k):
    chord(k, CTRL)


def physical_ctrl(k):
    chord(k, CTRL, ALT, META)


def hold(k, ms=1100):
    ui.pointer("keydown", k, "wait", ms, "keyup", k)
    time.sleep(0.4)


def accent(k=E, number=TWO, shot=None):
    hold(k)
    if shot:
        ui.capture(f"{shot}-{mode}")
    ui.key(number)


paste = home / "paste.qml"
paste.write_text("""import QtQuick
Window { visible: true; width: 420; height: 120; title: "PASTED:" + t.text
    TextInput { id: t; anchors.fill: parent; focus: true } }""")


def clipboard():
    p = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(paste)])
    ui.window("PASTED:")
    time.sleep(0.6)
    cmd(47)
    name = ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('PASTED:')) print(w.caption)")
    p.terminate()
    p.wait()
    time.sleep(0.4)
    return name.split("PASTED:")[-1].split(" \u2014 ")[0]


ui.hold_pointer()
time.sleep(2)
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)

# ---- TextEdit
letter = docs / "letter.txt"
letter.write_bytes(b"The quikc brown fox.\r\n")
log = open(f"{ui.OUT}/textedit-{mode}.log", "w")
app = subprocess.Popen(["shelf-textedit", str(letter)], stderr=log)
g = ui.window("letter.txt")
time.sleep(1.5)
ui.click(g[0] + 300, g[1] + g[3] - 60)
ui.type_text("we met at the caf")
accent(shot="textedit-accents")
ui.type_text(" ")
chord(QUOTE, SHIFT)
ui.type_text("yes")
chord(QUOTE, SHIFT)
ui.type_text(" --")
cmd(44)                                   # one Cmd+Z: the two hyphens again
ui.type_text(" okay ")
cmd(31)
want = "The quikc brown fox.\r\nWe met at the caf\u00e9 \u201cyes\u201d -- okay "
ui.check("TextEdit: accent, quotes, capital, Cmd+Z", letter.read_bytes().decode() == want, repr(letter.read_bytes().decode()))
time.sleep(1.2)
ui.capture(f"textedit-spelling-{mode}")
ui.move(g[0] + 34, g[1] + 48)
line = g[1] + 32 + 5 + 7                  # the first line of a plain text: under the title bar
ui.pointer("move", g[0] + 45, line, "wait", 100, "click", "right")
time.sleep(1)
ui.capture(f"textedit-suggestions-{mode}")
ui.key(108)
ui.key(28)
cmd(31)
ui.check("TextEdit: the suggestion replaces the word", letter.read_bytes().startswith(b"The quick brown fox.\r\n"), letter.read_bytes()[:24])
physical_ctrl(30)
ui.type_text("x")
physical_ctrl(18)
ui.type_text("y")
cmd(31)
ui.check("TextEdit: Ctrl+A and Ctrl+E", letter.read_bytes().startswith(b"xThe quick brown fox.y\r\n"), letter.read_bytes()[:26])
physical_ctrl(30)
physical_ctrl(37)
cmd(31)
ui.check("TextEdit: Ctrl+K", letter.read_bytes().startswith(b"\r\nWe met"), letter.read_bytes()[:20])
physical_ctrl(21)
cmd(31)
ui.check("TextEdit: Ctrl+Y", letter.read_bytes().startswith(b"xThe quick brown fox.y\r\n"), letter.read_bytes()[:26])
ui.pointer("move", g[0] + 45, line, "wait", 100, "click", "wait", 60, "click")
time.sleep(0.8)
cmd(46)
ui.check("double click: a word", clipboard() == "quick", clipboard())
ui.click(g[0] + 300, g[1] + 12)
ui.pointer("move", g[0] + 45, line, "wait", 700, "click", "wait", 60, "click", "wait", 60, "click")
time.sleep(0.8)
cmd(46)
ui.check("triple click: the paragraph", clipboard().strip() == "xThe quick brown fox.y", clipboard())

# ---- code stays as typed
code = docs / "tool.py"
code.write_bytes(b"")
subprocess.run(["shelf-textedit", str(code)], timeout=10)
g = ui.window("tool.py")
time.sleep(1)
ui.click(g[0] + 200, g[1] + g[3] - 60)
ui.type_text("say ")
chord(QUOTE, SHIFT)
ui.type_text("quikc--")
cmd(31)
ui.check("code: nothing replaced", code.read_bytes() == b'say "quikc--', code.read_bytes())

# ---- a switch in System Settings counts in the open TextEdit
settings = subprocess.Popen(["shelf-settings", "--pane", "keyboard"], stderr=open(f"{ui.OUT}/settings-{mode}.log", "w"))
s = ui.window("org.shelf.settings", 15)
time.sleep(2.5)
ui.capture(f"settings-text-input-{mode}")
conf = Path(os.environ["XDG_CONFIG_HOME"]) / "shelf/textinput.conf"
x, y = s[0] + s[2] - 48, s[1] + 575       # the accent switch in Text Input (settings-text-input-*.png)
ui.click(x, y)
ui.check("Settings writes the switch", conf.exists() and "accents=false" in conf.read_text(), conf.read_text() if conf.exists() else "no file")


def front(what):
    ui.kwin_js("for (const w of workspace.windowList()) if ((w.resourceClass + w.caption).includes('%s')) workspace.activeWindow = w" % what)
    time.sleep(0.6)


front("tool.py")
hold(E)
cmd(31)
ui.check("the open TextEdit repeats the letter now", code.read_bytes().count(b"e") > 4, code.read_bytes())
front("org.shelf.settings")
ui.click(x, y)
ui.check("and back on", "accents=true" in conf.read_text(), conf.read_text())
# its search field
ui.click(s[0] + 110, s[1] + 75)
ui.type_text("caf")
accent(shot="settings-accents")
cmd(30)
cmd(46)
got = clipboard()                         # before it goes: the clipboard is the app's
settings.terminate()
settings.wait()
ui.check("Settings' search field", got == "caf\u00e9", got)
app.terminate()
time.sleep(1)

# ---- a multi-line field in QML: Jarvis' composer (nothing is sent)
jarvis = subprocess.Popen(["shelf-jarvis"], stderr=open(f"{ui.OUT}/jarvis-{mode}.log", "w"))
j = ui.window("org.shelf.jarvis", 15)
time.sleep(2)
cx, cy = j[0] + 370, j[1] + j[3] - 33    # beside the + button
ui.click(cx, cy)
ui.type_text("the quikc fox ")
time.sleep(1.2)
ui.capture(f"jarvis-spelling-{mode}")
ui.pointer("move", cx + 20, cy, "wait", 100, "click", "right")
time.sleep(1)
ui.capture(f"jarvis-suggestions-{mode}")
ui.key(108)
ui.key(28)
cmd(30)
cmd(46)
got = clipboard()
ui.check("QML: the suggestion replaces the word", got.strip() == "the quick fox", repr(got))
jarvis.terminate()
time.sleep(1)

# ---- Finder: rename
box = docs / "box"
box.mkdir()
(box / "plan.txt").write_text("x")
finder = subprocess.Popen(["shelf-finder", str(box)], stderr=open(f"{ui.OUT}/finder-{mode}.log", "w"))
f = ui.window("org.shelf.finder", 15)
time.sleep(2.5)
ui.type_text("pl")                        # type to select
time.sleep(1)
ui.key(28)
time.sleep(0.6)
ui.type_text("caf")
accent(shot="finder-accents")
ui.key(28)
time.sleep(1.2)
names = sorted(x.name for x in box.iterdir())
ui.check("Finder: renamed with an accent", names == ["caf\u00e9.txt"], names)
finder.terminate()
time.sleep(1)

# ---- Spotlight: Escape closes the popover first
ui.shell("ShowSpotlight", "")
time.sleep(1.2)
ui.type_text("caf")
hold(E)
ui.capture(f"spotlight-accents-{mode}")
ui.key(ui.ESC)
hold(E)
ui.key(TWO)
cmd(30)
cmd(46)
ui.key(ui.ESC)
ui.key(ui.ESC)
time.sleep(0.6)
got = clipboard()
ui.check("Spotlight", got == "cafe\u00e9", got)

# ---- Terminal: held keys repeat
out = home / "typed"
term = subprocess.Popen(["shelf-terminal", "-e", "sh", "-c", f"cat > {out}"], stderr=open(f"{ui.OUT}/terminal-{mode}.log", "w"))
t = ui.window("org.shelf.terminal", 15)
if t:
    time.sleep(2)
    hold(E)
    ui.key(28)
    chord(32, CTRL)
    time.sleep(0.5)
typed = out.read_bytes() if out.exists() else b""
ui.check("Terminal: a held letter repeats", typed.count(b"e") > 4 and typed.strip(b"e\n") == b"", typed)
term.terminate()
ui.finish()
