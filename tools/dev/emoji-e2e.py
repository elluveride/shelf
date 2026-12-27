#!/usr/bin/env python3
"""Emoji & Symbols (Ctrl+Cmd+Space) with real keys in a nested session: into TextEdit (one, one with a skin tone, a family of
seven code points), a System Settings field, Spotlight, a GTK app, plain Qt and Terminal; what is on the clipboard before is on it
afterwards, a password field gets nothing, and without a window the emoji is only copied. Run like typing-e2e.py:
  SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/emoji-e2e.py [light|dark]" SHOT_APP_EXITS=1 \
  SHOT_APP_WAIT=300 tools/dev/kwin-shot.sh build <out> light-run-emoji"""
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
CTRL, META, ALT, SPACE, RIGHT = 29, 125, 56, 57, 106
THUMB, MEDIUM, FAMILY = "\U0001F44D", "\U0001F44D\U0001F3FD", "\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466"
KEPT = "kept <b>as it was</b>"


def chord(k, *mods, settle=0.5):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "wait", 30, "key", k, "wait", 30, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(settle)


def viewer(settle=1.0):
    chord(SPACE, CTRL, META, settle=settle)


def pick(words, shot=None):
    viewer()
    ui.type_text(words)
    time.sleep(0.4)
    if shot:
        ui.capture(f"{shot}-{mode}")
    ui.key(ui.RETURN, settle=1.2)


helper = home / "clip.py"
helper.write_text("""import sys, gi
gi.require_version("Gtk", "3.0"); gi.require_version("Gdk", "3.0")
from gi.repository import Gtk, Gdk, GLib, GdkPixbuf
c = Gtk.Clipboard.get(Gdk.SELECTION_CLIPBOARD)
w = Gtk.Window(); w.set_title("CLIP"); w.set_default_size(120, 60); w.show_all()
w.connect("destroy", Gtk.main_quit)
def go():
    if sys.argv[1] == "set":
        c.set_text(sys.argv[2], -1)
    elif sys.argv[1] == "picture":
        c.set_image(GdkPixbuf.Pixbuf.new_from_bytes(GLib.Bytes.new(bytes(range(240)) * 40), GdkPixbuf.Colorspace.RGB, False, 8, 80, 40, 240))
    elif sys.argv[1] == "getpicture":
        p = c.wait_for_image()
        print(p and (p.get_width(), p.get_height(), p.get_pixels() == bytes(range(240)) * 40), flush=True); Gtk.main_quit()
    else:
        print(repr(c.wait_for_text()), flush=True); Gtk.main_quit()
    return False
GLib.timeout_add(700, go); Gtk.main()""")


def clipboard(how="get"):
    out = subprocess.run([sys.executable, str(helper), how], capture_output=True, text=True, timeout=20, env=dict(os.environ, GDK_BACKEND="wayland")).stdout
    time.sleep(0.5)
    return out.strip()


def front(what):
    ui.kwin_js("for (const w of workspace.windowList()) if ((w.resourceClass + w.caption).includes('%s')) workspace.activeWindow = w" % what)
    time.sleep(0.6)


def caption(start):
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.startsWith('%s:')) print(w.caption)" % start).split(":", 1)[-1].split(" \u2014 ")[0]


ui.hold_pointer()
time.sleep(2)
holder = subprocess.Popen([sys.executable, str(helper), "set", KEPT], stdout=subprocess.DEVNULL, env=dict(os.environ, GDK_BACKEND="wayland"))
ui.window("CLIP")
time.sleep(1.5)
ui.check("the clipboard before", clipboard() == repr(KEPT), clipboard())

# ---- TextEdit: directly, one step to undo each
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
letter = docs / "letter.txt"
letter.write_bytes(b"")
app = subprocess.Popen(["shelf-textedit", str(letter)], stderr=open(f"{ui.OUT}/textedit-{mode}.log", "w"))
g = ui.window("letter.txt")
time.sleep(1.5)
ui.click(g[0] + 300, g[1] + g[3] - 60)
ui.type_text("Hi ")
viewer()
ui.capture(f"textedit-viewer-{mode}")
ui.key(ui.ESC)
pick("thumbs up", shot="textedit-search")
ui.type_text(" ")
viewer()
ui.type_text("thumbs up")
chord(ui.DOWN, ALT)                       # its skin tones
for _ in range(3):
    ui.key(RIGHT)
ui.capture(f"textedit-tones-{mode}")
ui.key(ui.RETURN, settle=1)
ui.type_text(" ")
pick("family man woman girl boy")
ui.type_text(".")
chord(31, CTRL)
want = f"Hi {THUMB} {MEDIUM} {FAMILY}."
ui.check("TextEdit: plain, skin tone, family", letter.read_text() == want, letter.read_text())
chord(44, CTRL)
chord(44, CTRL)
chord(31, CTRL)
ui.check("TextEdit: Undo takes the family back whole", letter.read_text() == want[:-1 - len(FAMILY)], letter.read_text())
viewer()
ui.capture(f"textedit-recent-{mode}")
ui.key(ui.ESC)
ui.type_text("ok")
chord(31, CTRL)
ui.check("Escape: the keyboard is TextEdit's again", letter.read_text().endswith("ok"), letter.read_text())
app.terminate()
time.sleep(0.8)
ui.check("the clipboard is untouched", clipboard() == repr(KEPT), clipboard())

# ---- Settings' search field
settings = subprocess.Popen(["shelf-settings", "--pane", "keyboard"], stderr=open(f"{ui.OUT}/settings-{mode}.log", "w"))
s = ui.window("org.shelf.settings", 15)
time.sleep(2.5)
ui.click(s[0] + 110, s[1] + 75)
pick("thumbs up")                         # the tone chosen last is kept
pick("family man woman girl boy")
ui.capture(f"settings-field-{mode}")
chord(30, CTRL)
chord(46, CTRL)
got = clipboard()
ui.check("a Settings field", got == repr(MEDIUM + FAMILY), got)
settings.terminate()
holder.terminate()
holder = subprocess.Popen([sys.executable, str(helper), "set", KEPT], stdout=subprocess.DEVNULL, env=dict(os.environ, GDK_BACKEND="wayland"))
ui.window("CLIP")
time.sleep(1.5)

# ---- a GTK app: pasted
gtk = home / "plain-gtk.py"
gtk.write_text("""import gi
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk
w = Gtk.Window(); w.set_default_size(500, 160); b = Gtk.Box(orientation=1); w.add(b); e = Gtk.Entry(); p = Gtk.Entry(); p.set_visibility(False)
p.set_input_purpose(Gtk.InputPurpose.PASSWORD); b.add(e); b.add(p)
f = lambda *_: w.set_title("GTK:" + e.get_text() + "|" + p.get_text())
e.connect("changed", f); p.connect("changed", f); f(); w.connect("destroy", Gtk.main_quit); w.show_all(); Gtk.main()""")
a = subprocess.Popen([sys.executable, str(gtk)], env=dict(os.environ, GDK_BACKEND="wayland"), stderr=subprocess.DEVNULL)
ui.window("GTK:")
time.sleep(1.5)
ui.type_text("a")
viewer()
ui.capture(f"gtk-viewer-{mode}")
ui.type_text("thumbs up")
ui.key(ui.RETURN, settle=1.5)
pick("family man woman girl boy")
ui.type_text("b")
time.sleep(0.6)
ui.check("GTK: tone and family", caption("GTK") == f"a{MEDIUM}{FAMILY}b|", caption("GTK"))
ui.check("the clipboard is what it was", clipboard() == repr(KEPT), clipboard())
front("GTK:")
ui.key(ui.TAB)
viewer()
ui.capture(f"password-{mode}")
ui.type_text("thumbs up")
ui.key(ui.RETURN, settle=1.2)
ui.capture(f"copied-{mode}")
ui.check("password field: nothing inserted", caption("GTK").endswith("b|"), caption("GTK"))
got = clipboard()
ui.check("  but copied", got == repr(MEDIUM), got)
a.terminate()
holder.terminate()
holder = subprocess.Popen([sys.executable, str(helper), "set", KEPT], stdout=subprocess.DEVNULL, env=dict(os.environ, GDK_BACKEND="wayland"))
ui.window("CLIP")
time.sleep(1.5)

# ---- plain Qt
qml = home / "plain.qml"
qml.write_text("""import QtQuick
Window { visible: true; width: 420; height: 120; title: "QT:" + t.text
    TextInput { id: t; anchors.fill: parent; focus: true } }""")
q = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(qml)])
ui.window("QT:")
time.sleep(1.2)
pick("family man woman girl boy")
pick("thumbs up")
ui.check("Qt: family and tone", caption("QT") == FAMILY + MEDIUM, caption("QT"))
q.terminate()
time.sleep(0.6)

# ---- Terminal: its own paste keys
out = home / "typed"
term = subprocess.Popen(["shelf-terminal", "-e", "sh", "-c", f"cat > {out}"], stderr=open(f"{ui.OUT}/terminal-{mode}.log", "w"))
ui.window("org.shelf.terminal", 15)
time.sleep(2.5)
pick("thumbs up")
ui.key(ui.RETURN)
chord(32, CTRL)
got = out.read_text() if out.exists() else ""
ui.check("Terminal", got.strip() == MEDIUM, repr(got))
term.terminate()
time.sleep(0.8)
ui.check("the clipboard is still what it was", clipboard() == repr(KEPT), clipboard())

# ---- Spotlight stays open under it
ui.shell("ShowSpotlight", "")
time.sleep(1.2)
ui.type_text("a")
viewer()
ui.capture(f"spotlight-viewer-{mode}")
ui.type_text("thumbs up")
ui.key(ui.RETURN, settle=1)
pick("family man woman girl boy")
ui.type_text("b")
ui.capture(f"spotlight-after-{mode}")
chord(30, CTRL)
chord(46, CTRL)
ui.key(ui.ESC)
ui.key(ui.ESC)
time.sleep(0.8)
got = clipboard()
ui.check("Spotlight: tone and family, and typing goes on there", got == repr(f"a{MEDIUM}{FAMILY}b"), got)

# ---- the shell's Emacs keys, as keyd sends them
ui.shell("ShowSpotlight", "")
time.sleep(1.2)
ui.type_text("xyz")
chord(30, CTRL, ALT, META)
ui.type_text("w")
chord(37, CTRL, ALT, META)
chord(30, CTRL)
chord(46, CTRL)
ui.key(ui.ESC)
ui.key(ui.ESC)
time.sleep(0.6)
got = clipboard()
ui.check("Spotlight: Ctrl+A and Ctrl+K", got == repr("w"), got)

# ---- no window: copied, and it says so
holder.terminate()
time.sleep(1)
pick("thumbs up", shot="nowhere")
ui.capture(f"nowhere-banner-{mode}")
got = clipboard()
ui.check("no window: copied", got == repr(MEDIUM), got)

# ---- the mouse, and the way a menu opens it: at the pointer, press and hold the first one found, click the darkest tone
time.sleep(1)
ui.move(600, 400)
subprocess.run(["gdbus", "call", "--session", "-d", "org.shelf.Shell", "-o", "/Emoji", "-m", "org.shelf.Emoji.Show"], check=True, stdout=subprocess.DEVNULL)
time.sleep(1)
ui.type_text("thumbs up")
time.sleep(0.4)
ui.pointer("move", 618, 471, "wait", 100, "down", "wait", 900, "up")
time.sleep(0.4)
ui.capture(f"hold-{mode}")
ui.click(618 + 90, 471 - 48)
time.sleep(1)
got = clipboard()
ui.check("menu, press and hold, click a tone", got == repr("\U0001F44D\U0001F3FF"), got)

# ---- a picture comes back as it was
holder = subprocess.Popen([sys.executable, str(helper), "picture"], stdout=subprocess.DEVNULL, env=dict(os.environ, GDK_BACKEND="wayland"))
ui.window("CLIP")
time.sleep(1.5)
q = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(qml)])
ui.window("QT:")
time.sleep(1.2)
pick("family man woman girl boy")
time.sleep(1)
got = clipboard("getpicture")
ui.check("a picture on the clipboard survives", caption("QT") == FAMILY and got == "(80, 40, True)", f"{caption('QT')} {got}")
q.terminate()
holder.terminate()
ui.finish()
