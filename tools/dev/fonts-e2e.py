#!/usr/bin/env python3
"""Settings > Appearance > Font and Fixed-width font, clicked for real, with Finder, TextEdit, Terminal, Activity Monitor, another
program's window and the shell open: all of them have to change at once, other apps' settings with them, the lock screen after them,
and going back has to give the same pictures as before, pixel for pixel.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHELL_WRAP="bash tools/dev/with-uitree.sh" SHOT_APP_EXITS=1 SHOT_APP_WAIT=400 \\
  SHOT_APP_CMD="python3 tools/dev/fonts-e2e.py light [font] [fixed font]" tools/dev/kwin-shot.sh build <out> light-run-fonts"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
os.environ.update(QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{os.environ['UIDRIVE_BUILD']}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
FONT = sys.argv[2] if len(sys.argv) > 2 else "Adwaita Sans"
CODE = sys.argv[3] if len(sys.argv) > 3 else "Hack"
CONFIG, HOME = Path(os.environ["XDG_CONFIG_HOME"]), Path(os.environ["HOME"])
assert ".cache" in str(CONFIG) and ".cache" in str(HOME), "only in the harness's throwaway home"
PREFIX = next(d for d in os.environ["XDG_DATA_DIRS"].split(":") if d.endswith("/prefix/share"))[:-6]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{PREFIX}/bin:" + os.environ["PATH"])
CTRL = 29


def start(*cmd):
    return subprocess.Popen(list(map(str, cmd)), stdout=open(f"{ui.OUT}/fonts-{Path(cmd[0]).name}-{MODE}.log", "w"), stderr=subprocess.STDOUT)


def place(match, x, y, w, h):
    ui.check(f"{match} has a window", ui.window(match, 20) is not None)
    ui.kwin_js("for (const w of workspace.windowList()) if ((w.resourceClass + ' ' + w.caption).includes(%s)) w.frameGeometry = {x: %d, y: %d, width: %d, height: %d};" % (json.dumps(match), x, y, w, h))


def fonts(program):
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree." + program.replace("-", "_"), "/UiTree", "org.shelf.UiTree", "Fonts"],
                       capture_output=True, text=True)
    return json.loads(json.loads(r.stdout)["data"][0]) if r.returncode == 0 else {"texts": {}, "app": r.stderr}


def find(text, wait=6):
    """the box of a control in Settings, when it has come to rest"""
    end, last = time.time() + wait, None
    while time.time() < end:
        a = a11y.app("ettings", 1)
        for _, _, n, _, box in a11y.walk(a) if a else []:
            if (n == text or n.startswith(text + ",")) and box[0] > 100 and box[2] > 0:
                if box == last:
                    return box
                last = box
                break
        time.sleep(0.3)
    return None


def scroll_to_fonts():
    g = ui.window("org.shelf.settings", 5)
    ui.move(g[0] + 450, g[1] + 400)
    for _ in range(30):
        box = find("Fixed-width font", 1.2)
        if box and box[1] + box[3] < g[3] - 20:
            return
        ui.pointer("wheel", 15, 3)
        time.sleep(0.3)


def choose(row, letters, keys=()):
    """opens the pop-up of the row with the pointer and types the name"""
    box = find(row)
    ui.check(f"there is a row {row!r}", box is not None)
    g = ui.window("org.shelf.settings", 2)
    ui.click(g[0] + box[0] + box[2] - 24, g[1] + box[1] + box[3] / 2, 0.9)
    shot = ui.capture(f"fonts-menu-{'fixed' if 'Fixed' in row else 'text'}-{MODE}")
    if letters:
        ui.type_text(letters)
    for k in keys:
        ui.key(k)
        ui.capture(f"fonts-keys-{'fixed' if 'Fixed' in row else 'text'}-{MODE}")
    ui.key(ui.RETURN, 0.1)
    return shot


def conf():
    f = CONFIG / "shelf/shell.conf"   # not there before the first choice
    return f.read_text() if f.exists() else ""


def screen(name):
    ui.move(1436, 500, 1.2)
    return Image.open(ui.capture(f"fonts-{name}-{MODE}")).convert("RGB")


def same(a, b, but=()):
    """the box of what differs, None = nothing; `but`: places that move by themselves; the glass under the Dock flickers by 4 of 255"""
    a, b = a.copy(), b.copy()
    for box in but:
        for im in (a, b):
            im.paste((0, 0, 0), box)
    return ImageChops.difference(a, b).point(lambda v: 255 if v > 5 else 0).getbbox()


def match(name):
    return subprocess.run(["fc-match", "-f", "%{family}", name], capture_output=True, text=True).stdout


def gnome(key):
    return subprocess.run(["gsettings", "get", "org.gnome.desktop.interface", key], capture_output=True, text=True).stdout.strip().strip("'")


ui.hold_pointer()
(HOME / "Documents").mkdir(exist_ok=True)
for n in ("Notes.txt", "Practice plan.txt", "Season.txt"):
    (HOME / "Documents" / n).write_text("Fixed width: 0O 1l\n")
other = HOME / "other.qml"
other.write_text('import QtQuick\nimport QtQuick.Controls\nWindow { visible: true; width: 300; height: 120; title: "Another Program"; Label { anchors.centerIn: parent; text: "The quick brown fox" } }')


def arrange():
    """the same windows in the same places, freshly opened"""
    out = [start("shelf-finder", HOME / "Documents"), start("shelf-textedit", HOME / "Documents/Notes.txt"), start("shelf-terminal"), start("/usr/lib/qt6/bin/qml", other)]
    place("org.shelf.finder", 10, 40, 640, 330)
    place("org.shelf.textedit", 10, 380, 420, 240)
    place("org.shelf.terminal", 440, 380, 250, 240)
    place("Another Program", 10, 630, 300, 120)
    out.append(start("shelf-settings", "--pane", "appearance"))
    place("org.shelf.settings", 700, 40, 730, 720)
    time.sleep(2)
    scroll_to_fonts()
    ui.click(1300, 780)   # nothing has the keyboard's caret
    time.sleep(4)
    return out


apps = arrange()
CLOCK = (1160, 0, 1440, 26)
GREETING = (440, 411, 690, 620)   # what the login shell prints about this computer: free memory
before = screen("before")
again = screen("before")
print("     moves by itself:", same(before, again, [CLOCK]))
globals_now = lambda: (CONFIG / "kdeglobals").read_text().strip() if (CONFIG / "kdeglobals").exists() else ""
kde_before = globals_now()
gtk_before = gnome("font-name"), gnome("monospace-font-name")
fc_before = match("sans-serif"), match("monospace")
app_before = fonts("qml")["app"]
ui.check("before: SF Pro", fc_before[0].startswith("SF Pro") and set(fonts("shelf-finder")["texts"]) <= {"SF Pro Text", "SF Pro Display"}, (fc_before, fonts("shelf-finder")))

choose("Font", FONT.lower())
# from the saved choice on: how long the pop-up takes on a busy computer is not the question here
ui.wait_for(lambda: f"font={FONT}" in conf(), 15)
at = time.time()
ok = ui.wait_for(lambda: FONT in fonts("shelf-shell")["texts"] and FONT in fonts("shelf-finder")["texts"], 4)
ui.check("the shell and an open Finder change at once", ok, f"{time.time() - at:.1f} s after the choice was saved, this script's questions included")
ui.check("the choice is saved", f"font={FONT}" in conf(), conf())
choose("Fixed-width font", CODE.lower())
ui.check("the fixed-width choice is saved", ui.wait_for(lambda: f"fontFixed={CODE}" in conf(), 15))
time.sleep(3)
for program in ("shelf-shell", "shelf-finder", "shelf-settings"):
    f = fonts(program)["texts"]
    ui.check(f"{program}: every text", FONT in f and not set(f) - {FONT, CODE, "SF Pro Text"} and f.get("SF Pro Text", 0) <= 2, f)   # the logo stays
f = fonts("shelf-textedit")["texts"]
ui.check("shelf-textedit: the plain text", CODE in f and "SF Pro Text" not in f and "SF Mono" not in f, f)
ui.check("shelf-terminal: the text", CODE in fonts("shelf-terminal")["texts"], fonts("shelf-terminal"))
after = screen("chosen")
for name, box in (("another program's title", (80, 632, 220, 656)), ("TextEdit's title", (80, 384, 250, 406)), ("the menu bar", (30, 0, 300, 24)), ("Terminal", (440, 410, 690, 600))):
    ui.check(f"{name} is written in the new font", same(before.crop(box), after.crop(box)) is not None)
ui.check("other apps: fontconfig", (match("sans-serif"), match("system-ui"), match("monospace")) == (FONT, FONT, CODE), (match("sans-serif"), match("monospace")))
ui.check("other apps: a running KDE app", ui.wait_for(lambda: fonts("qml")["app"] == FONT, 3), fonts("qml")["app"])
kde = (CONFIG / "kdeglobals").read_text()
ui.check("other apps: kdeglobals", f"font={FONT}," in kde and f"fixed={CODE}," in kde)
ui.check("other apps: GTK", (gnome("font-name").startswith(FONT), gnome("monospace-font-name").startswith(CODE)) == (True, True), (gnome("font-name"), gnome("monospace-font-name")))

ui.shell("OpenMenu", "apple")
time.sleep(1)
ui.capture(f"fonts-chosen-menu-{MODE}")
ui.check("the keys in the menus stay Apple's", fonts("shelf-shell")["texts"].get("SF Pro Text", 0) > 3, fonts("shelf-shell")["texts"])
ui.shell("CloseAll")
ui.shell("ToggleControlCenter")
time.sleep(1.5)
ui.capture(f"fonts-chosen-cc-{MODE}")
ui.shell("CloseAll")
ui.shell("ShowSpotlight", "note")
time.sleep(1.5)
ui.capture(f"fonts-chosen-spotlight-{MODE}")
ui.shell("CloseAll")

am = start("shelf-activity-monitor")
place("org.shelf.activitymonitor", 100, 60, 900, 500)
time.sleep(2)
f = fonts("shelf-activity-monitor")["texts"]
ui.check("an app opened later", FONT in f and "SF Pro Text" not in f, f)
ui.capture(f"fonts-chosen-activity-{MODE}")
am.terminate()
am.wait()

greeter = start("env", "QT_QUICK_BACKEND=software", "KSCREENLOCKER_USER=", "/usr/lib/kscreenlocker_greet", "--testing", "--shell", "org.shelf.lockscreen")
time.sleep(5)
f = fonts("kscreenlocker_greet")["texts"]
ui.check("the lock screen", FONT in f and not [x for x in f if x.startswith("SF")], f)
ui.capture(f"fonts-chosen-lock-{MODE}")
subprocess.run(["pkill", "-P", str(greeter.pid)])
greeter.kill()
greeter.wait()
time.sleep(1)

# ---- and back, once with the keys only
choose("Font", "", [102])            # Home: the default
choose("Fixed-width font", "", [102])
time.sleep(3)
ui.check("nothing is left in the settings file", "font" not in conf().lower(), conf())
# Qt smooths a text in grey instead of colour once anything about it has changed, be it one letter; opened again they compare
for p in apps:
    p.terminate()
    p.wait()
apps = arrange()
back = screen("back")
ui.check("going back gives the same picture", same(before, back, [CLOCK, GREETING]) is None, same(before, back, [CLOCK, GREETING]))
ui.check("fontconfig as before", (match("sans-serif"), match("monospace")) == fc_before)
ui.check("GTK as before", (gnome("font-name"), gnome("monospace-font-name")) == gtk_before)
ui.check("kdeglobals as before", globals_now() == kde_before)
ui.check("the other program's font as before", ui.wait_for(lambda: fonts("qml")["app"] == app_before, 3), (app_before, fonts("qml")["app"]))
for p in apps:
    p.terminate()
ui.finish()
