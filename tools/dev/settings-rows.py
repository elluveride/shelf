#!/usr/bin/env python3
"""Rows of System Settings that used to be greyed out, clicked for real: not whether the switch moves but whether it does what it says.
  badge    Notifications > app > Badge application icon: the red number on the Dock icon goes and comes
  spaces   Desktop & Dock > Displays have separate Spaces: KWin switches one display or both
  share    Notifications > when sharing the display: a screen recording hides banners, which wait in Notification Center
  nav      Keyboard > Keyboard navigation: where Tab goes in Settings and in TextEdit, which is open meanwhile
  replace  Keyboard > Text Replacements: added in the sheet, typed in TextEdit, not in a script
  night    Displays > Night Shift > Turn on until tomorrow: KWin's Night Light, and the shell ending it
  clock    General > Date & Time > Set time and date automatically, against mock-timedate.py
Since 1 January, only when named (a stand-in for orca and spd-say stands first in PATH, tools/dev/netmock/speech):
  gif      Accessibility > Motion > Auto-play animated images: Quick Look and Preview move, or don't
  wall     Wallpaper > Show on all Spaces: two Spaces with two pictures, sliding, in Mission Control
  battery  Battery > Last 24 Hours, Last 10 Days: SHELF_SYS with a battery, mock-upower.py --history
  speech   Accessibility > VoiceOver and Read & Speak: Cmd+F5 and Opt+Esc reach the stand-ins
  hover    Accessibility > Zoom > Hover Text: Command held over a label in Settings and a line in TextEdit
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHELL_WRAP="bash tools/dev/sound-wrap.sh" SHOT_KWIN_ARGS="--output-count 2" SHOT_APP_EXITS=1 SHOT_APP_WAIT=500 \\
  SHOT_APP_CMD="python3 tools/dev/settings-rows.py light [part]..." tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build <out> light-run-rows"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
PARTS = sys.argv[2:] or ["badge", "spaces", "share", "nav", "replace", "night", "clock"]
CONFIG, HOME = Path(os.environ["XDG_CONFIG_HOME"]), Path(os.environ["HOME"])
assert ".cache" in str(CONFIG) and ".cache" in str(HOME), "only in the harness's throwaway home"
PREFIX = next(d for d in os.environ["XDG_DATA_DIRS"].split(":") if d.endswith("/prefix/share"))[:-6]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{PREFIX}/bin:" + os.environ["PATH"])
APP = "shelf-settings"
app = None


def pane(name):
    global app
    ui.quit_apps(APP)
    time.sleep(1)
    app = subprocess.Popen([APP, "--pane", name], stdout=open(f"{ui.OUT}/settings-{MODE}.log", "a"), stderr=subprocess.STDOUT)
    assert ui.window("org.shelf.settings", 20), "Settings has no window"
    time.sleep(2)


def find(text, wait=5):
    """The box of a control: its whole name, or its own text after the row's label"""
    end, last = time.time() + wait, None
    while True:
        a = a11y.app("ettings", 1)
        for _, role, n, _, box in a11y.walk(a) if a else []:
            if role != "label" and (n == text or n.endswith(", " + text) or (text.endswith("*") and n.startswith(text[:-1]))) and box[0] > 100 and box[2] > 0:
                if box == last:
                    return box
                last = box
                break
        if time.time() > end:
            return None
        time.sleep(0.3)


def press(text, settle=0.8):
    box = find(text)
    ui.check(f"there is {text!r}", box is not None)
    if box:
        g = ui.window("org.shelf.settings", 2)
        ui.click(g[0] + box[0] + box[2] - min(18, box[2] / 2), g[1] + box[1] + box[3] / 2, settle)   # a switch is at the end of its row


def conf(name="shelf/shell.conf"):
    p = CONFIG / name
    return p.read_text() if p.exists() else ""


def shot(name):
    return Image.open(ui.capture(f"rows-{name}-{MODE}", cursor=False)).convert("RGB")


def chord(k, *mods, settle=0.4):
    ui.pointer(*[x for m in mods for x in ("keydown", m)], "wait", 30, "key", k, "wait", 30, *[x for m in reversed(mods) for x in ("keyup", m)])
    time.sleep(settle)


ui.hold_pointer()

if "badge" in PARTS:
    def red():   # the badge's own red in the Dock's strip
        im = shot("badge-dock")
        w, h = im.size
        return sum(1 for p in im.crop((0, h - 110, w, h)).get_flattened_data() if p[0] > 220 and 40 < p[1] < 80 and 30 < p[2] < 80)
    none = red()
    fake = subprocess.Popen([sys.executable, str(HERE.parent.parent / "shell/tests/fake-statusitem.py"), "--badge", "org.shelf.finder:7"], stdout=subprocess.DEVNULL)
    began = time.time()
    came = ui.wait_for(lambda: red() > none + 60, 30)
    ui.check("Finder has a badge", came, f"{none} -> {red()} red pixels after {time.time() - began:.1f} s")
    ui.check("the app is listed in Notifications", ui.wait_for(lambda: "org.shelf.finder\\name" in conf(), 5), conf()[-300:])
    pane("notifications/app/org.shelf.finder")
    press("Badge application icon*")
    ui.check("switched off: no badge", ui.wait_for(lambda: red() <= none + 5, 5), red())
    shot("badge-off")
    press("Badge application icon*")
    ui.check("switched on: the badge is back", ui.wait_for(lambda: red() > none + 60, 5), red())
    shot("badge-on")
    press("Allow notifications*")
    ui.check("an app that may not notify has none either", ui.wait_for(lambda: red() <= none + 5, 5), red())
    press("Allow notifications*")
    fake.terminate()

if "spaces" in PARTS:
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/VirtualDesktopManager", "--method",
                    "org.kde.KWin.VirtualDesktopManager.createDesktop", "1", "Two"], check=True, stdout=subprocess.DEVNULL)

    def where():
        return ui.kwin_js("print(workspace.screens.map(s => workspace.desktops.indexOf(workspace.currentDesktopForScreen(s))).join(','))")

    def go(i):
        ui.kwin_js(f"workspace.setCurrentDesktopForScreen(workspace.desktops[{i}], workspace.screens[0]); print('ok')")
        time.sleep(1.2)
        return where()
    go(0)
    ui.check("on, as in every Shelf session: one display switches", go(1) in ("1,0", "0,1"), where())
    go(0)
    pane("desktop-dock")
    g = ui.window("org.shelf.settings")
    for _ in range(40):
        if (find("Displays have separate Spaces*", 0.5) or [0, 1e9])[1] < g[3] - 40:
            break
        ui.pointer("move", g[0] + g[2] * 0.7, g[1] + g[3] * 0.6, "wheel", 15, 4)
        time.sleep(0.2)
    press("Displays have separate Spaces*")
    shot("spaces-off")
    ui.check("off: both displays switch", go(1) == "1,1" and go(0) == "0,0", where())
    press("Displays have separate Spaces*")
    shot("spaces-on")
    ui.check("on again: one display", go(1) in ("1,0", "0,1"), where())
    go(0)

if "share" in PARTS:
    def notify(title):
        subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications", "--method",
                        "org.freedesktop.Notifications.Notify", "Messages", "0", "org.shelf.textedit", title, "Text", "[]", "{}", "0"], check=True, stdout=subprocess.DEVNULL)
        time.sleep(1.2)

    def shown(title):
        return a11y.find("shelf-shell", title + "*", wait=1.5) is not None

    def record():
        p = subprocess.Popen([f"{PREFIX}/bin/shelf-screenshot"], env=os.environ | {"SHELF_SCREENSHOT_MODE": "recordScreen", "SHELF_SCREENSHOT_AUTOCAPTURE": "1"},
                             stdout=open(f"{ui.OUT}/record-{MODE}.log", "a"), stderr=subprocess.STDOUT)
        ok = ui.wait_for(lambda: "kwin-screencast" in subprocess.run(["pw-dump"], capture_output=True, text=True).stdout, 15)
        ui.check("the screen is being recorded", ok, open(f"{ui.OUT}/record-{MODE}.log").read()[-200:])
        for n in json.loads(subprocess.run(["pw-dump"], capture_output=True, text=True).stdout):
            props = n.get("info", {}).get("props", {}) or {}
            if "kwin-screencast" in str(props.get("media.name")):
                print("     ", props.get("media.name"), props.get("node.name"), props.get("media.class"), flush=True)
        time.sleep(1)
        return p
    pane("notifications")
    rec = record()
    notify("Before the change")
    ui.check("Notifications On (as it was): a banner while recording", shown("Before the change"))
    press("Notifications On")
    ui.type_text("notifications off")
    ui.key(ui.RETURN)
    ui.check("the setting is saved", ui.wait_for(lambda: "whenSharing=false" in conf(), 4), conf()[-200:])
    ui.check("the banner on the screen goes", ui.wait_for(lambda: not shown("Before the change"), 5))
    notify("Private message")
    ui.check("no banner while recording", not shown("Private message"))
    shot("share-off")
    ui.shell("ToggleNotificationCenter")
    time.sleep(1.5)
    ui.check("it waits in Notification Center", shown("Messages") or shown("Private message"))
    shot("share-center")
    ui.shell("CloseAll")
    rec.terminate()
    rec.wait(20)
    time.sleep(1.5)
    notify("After the recording")
    ui.check("a banner again afterwards", shown("After the recording"))
    shot("share-after")

if "nav" in PARTS or "replace" in PARTS:
    docs = HOME / "Documents"
    docs.mkdir(parents=True, exist_ok=True)

if "nav" in PARTS:
    def stops(program, n=14):
        out = []
        for _ in range(n):
            ui.key(ui.TAB, 0.25)
            f = a11y.focused(program)
            out.append((f[1], f[2][:40]) if f else None)
        return out
    BUTTONS = {"push button", "button", "check box", "radio button", "toggle button", "combo box", "slider", "push button menu", "list item"}

    def buttons(s):
        return [x for x in s if x and x[0] in BUTTONS]
    pane("keyboard")
    on = stops("ettings")
    ui.check("on: Tab reaches buttons and switches", len(buttons(on)) >= 5, on[:6])
    pane("keyboard")
    press("Keyboard navigation*")
    ui.check("saved for every app", ui.wait_for(lambda: "keyboardNavigation=false" in conf("shelf/textinput.conf"), 4), conf("shelf/textinput.conf"))
    shot("nav-off")
    off = stops("ettings")
    ui.check("off: Tab passes them by", not buttons(off), off)
    letter = docs / "letter.txt"
    letter.write_text("one\n")
    te = subprocess.Popen(["shelf-textedit", str(letter)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ui.window("letter.txt")
    time.sleep(1.5)
    chord(33, 29)   # Cmd+F: the find bar has fields and buttons
    ui.check("off: only fields in TextEdit's find bar", not buttons(stops("extedit", 8)), stops("extedit", 8))
    pane("keyboard")
    press("Keyboard navigation*")
    ui.quit_apps(APP)
    time.sleep(1.5)
    ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('letter.txt')) workspace.activeWindow = w; print('ok')")
    time.sleep(0.5)
    chord(33, 29)
    again = stops("extedit", 10)
    ui.check("on again, in the app that was open: buttons too", len(buttons(again)) >= 2, again)
    shot("nav-textedit")
    te.terminate()

if "replace" in PARTS:
    pane("keyboard")
    g = ui.window("org.shelf.settings")
    for _ in range(40):
        if (find("Text Replacements\u2026", 0.5) or [0, 1e9])[1] < g[3] - 40:
            break
        ui.pointer("move", g[0] + g[2] * 0.7, g[1] + g[3] * 0.6, "wheel", 15, 4)
        time.sleep(0.2)
    press("Text Replacements\u2026", 1.2)
    ui.type_text("omw")
    ui.key(ui.RETURN)
    ui.type_text("On my way to practice")
    shot("replace-typing")
    ui.key(ui.RETURN)
    ui.check("saved", ui.wait_for(lambda: "practice" in conf("shelf/textinput.conf"), 4), conf("shelf/textinput.conf"))
    ui.type_text("cb")
    ui.key(ui.RETURN)
    ui.type_text("Coach Becker")
    ui.key(ui.RETURN, 0.8)
    shot("replace-list")
    press("omw, replaced with*")
    press("Remove")
    ui.check("removed", ui.wait_for(lambda: "practice" not in conf("shelf/textinput.conf"), 4))
    shot("replace-removed")
    ui.quit_apps(APP)
    time.sleep(1)
    for name, want in (("note.txt", "Coach Becker said"), ("script.py", "cb said")):
        f = docs / name
        f.write_text("")
        te = subprocess.Popen(["shelf-textedit", str(f)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        ui.window(name)
        time.sleep(1.5)
        ui.type_text("cb said")
        chord(31, 29, settle=1)   # Cmd+S
        ui.check(f"typed in {name}", ui.wait_for(lambda: f.read_text().strip() == want, 4), f.read_text())
        if name == "note.txt":
            shot("replace-textedit")
        te.terminate()
        te.wait(5)

if "night" in PARTS:
    def light():
        out = subprocess.run(["busctl", "--user", "--json=short", "call", "org.kde.KWin", "/org/kde/KWin/NightLight", "org.freedesktop.DBus.Properties", "GetAll", "s",
                              "org.kde.KWin.NightLight"], capture_output=True, text=True).stdout
        return {k: v["data"] for k, v in json.loads(out)["data"][0].items()} if out else {}
    print("     night light", light(), flush=True)
    pane("displays/nightshift")
    shot("night-before")
    if light().get("available"):
        press("Turn on until tomorrow*")
        ui.check("KWin's Night Light is on all the time", ui.wait_for(lambda: light().get("enabled") and light().get("mode") == 0 and light().get("running"), 6), light())
        shot("night-on")
        until = re.search(r"At=(\S+)", conf("shelf/nightshift"))
        ui.check("with an end", until is not None, conf("shelf/nightshift"))
        subprocess.run(["kwriteconfig6", "--notify", "--file", "shelf/nightshift", "--group", "Until", "--key", "At", time.strftime("%Y-%m-%dT%H:%M:%S", time.localtime(time.time() + 6))])
        time.sleep(3)
        ui.check("not over yet", light().get("enabled"), light())
        ui.check("over: the shell brings back what was set", ui.wait_for(lambda: not light().get("enabled"), 12), light())
        ui.check("nothing is left behind", "At=" not in conf("shelf/nightshift") and "Before" not in conf("shelf/nightshift"), conf("shelf/nightshift"))

if "clock" in PARTS:
    ready = Path(os.environ["NETMOCK_TMP"]) / "timedate.ready"
    mock = subprocess.Popen([sys.executable, str(HERE / "netmock/mock-timedate.py"), "--ready", str(ready)])
    ui.wait_for(ready.exists, 10)
    pane("general/datetime")
    press("Set time and date automatically*")
    calls = ui.mock_calls("SetNTP", "org.freedesktop.timedate1")
    ui.check("timedated is asked, with the password dialog allowed", len(calls) == 1 and calls[0]["body"] == [False, True], calls)
    shot("clock-off")
    press("Set time and date automatically*")
    ui.check("and back", len(ui.mock_calls("SetNTP", "org.freedesktop.timedate1")) == 2)
    shot("clock-on")
    mock.terminate()

if "gif" in PARTS:
    from PIL import ImageDraw
    pics = HOME / "Pictures"
    pics.mkdir(parents=True, exist_ok=True)
    frames = []
    for i in range(8):
        im = Image.new("RGB", (480, 320), (30, 90, 200))
        ImageDraw.Draw(im).ellipse((20 + i * 50, 110, 120 + i * 50, 210), fill=(250, 220, 40))
        frames.append(im)
    kinds = ["gif", "png"] + (["webp"] if os.environ.get("ROWS_WEBP") else [])
    for k in kinds:
        frames[0].save(pics / f"ball.{k}", save_all=True, append_images=frames[1:], duration=120, loop=0)

    def moves(name):
        """Does the picture in that window change within a second and a half?"""
        x, y, w, h = ui.window(name, 15)
        seen = set()
        for i in range(6):
            seen.add(shot(f"gif-{i}").crop((int(x + w * 0.2), int(y + h * 0.3), int(x + w * 0.8), int(y + h * 0.8))).tobytes())
            time.sleep(0.25)
        return len(seen) > 1
    for on in (True, False):
        if not on:
            pane("accessibility/motion")
            shot("gif-row")
            press("Auto-play animated images*")
            ui.check("saved", ui.wait_for(lambda: "autoPlayImages=false" in conf(), 4))
            ui.quit_apps(APP)
        for k in kinds:
            for program in ("shelf-quicklook", "shelf-preview"):
                p = subprocess.Popen([program, str(pics / f"ball.{k}")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                ui.window(f"ball.{k}", 15)
                time.sleep(2)
                ui.check(f"{k} in {program}: {'moves' if on else 'stands still'}", moves(f"ball.{k}") == on)
                p.terminate()
                p.wait(10)
                time.sleep(0.5)

if "wall" in PARTS:
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/VirtualDesktopManager", "--method",
                    "org.kde.KWin.VirtualDesktopManager.createDesktop", "1", "Desktop 2"], check=True, stdout=subprocess.DEVNULL)

    def space(i, settle=1.5):
        ui.kwin_js(f"workspace.currentDesktop = workspace.desktops[{i}]; print('ok')")
        time.sleep(settle)

    def corner(im):   # the desktop right of every window, above the Dock
        w, h = im.size
        return im.crop((w - 60, h // 2, w - 10, h // 2 + 120)).resize((1, 1)).getpixel((0, 0))

    def far(a, b):
        return max(abs(x - y) for x, y in zip(a, b)) > 12
    before = corner(shot("wall-before"))
    pane("wallpaper")
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('settings')) { w.desktops = []; w.frameGeometry = {x: 20, y: 40, width: 760, height: 800} } print('ok')")
    time.sleep(1)
    press("Show on all Spaces*")
    ui.check("saved", ui.wait_for(lambda: "wallpaperOnAllSpaces=false" in conf(), 4))
    time.sleep(3)
    ui.check("nothing changes yet", not far(before, corner(shot("wall-off"))))
    space(1)
    ui.click(20 + 232 + 74 + 2 * 117, 40 + 430, 3)   # the third of the pictures
    print("     ", [x for x in conf().splitlines() if "paper" in x], flush=True)
    two = corner(shot("wall-space2"))
    ui.check("Space 2 has its own", far(before, two), (before, two))
    space(0)
    ui.check("Space 1 kept its picture", not far(before, corner(shot("wall-space1"))), corner(shot("wall-space1")))
    space(1, 0.12)
    shot("wall-sliding")
    time.sleep(1.5)
    pictures = ui.kwin_js("print(workspace.stackingOrder.filter(w => w.layer === 0 || w.desktops.length === 1).map(w => w.desktops.map(d => d.name).join('+')).join(','))")
    ui.check("one surface on each Space", "Desktop 2" in pictures, pictures)
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/component/kwin", "--method", "org.kde.kglobalaccel.Component.invokeShortcut",
                    "Shelf Mission Control Spaces"], stdout=subprocess.DEVNULL)
    time.sleep(2)
    im = shot("wall-mission-control")
    w, h = im.size
    edge = im.crop((w - 60, h // 2, w - 10, h // 2 + 120)).resize((1, 1)).getpixel((0, 0))
    ui.check("Mission Control has the picture of Space 2", not far(two, edge), (two, edge))
    ui.key(1, 1.5)
    press("Show on all Spaces*", 3)
    space(0)
    ui.check("on again: everywhere the one that was seen", not far(two, corner(shot("wall-on"))), (two, corner(shot("wall-on"))))

if "battery" in PARTS:
    sysfs = HOME / "sys"
    bat = sysfs / "class/power_supply/BAT0"
    bat.mkdir(parents=True, exist_ok=True)
    for k, v in {"type": "Battery", "capacity": "50", "status": "Discharging", "present": "1", "energy_full": "45", "energy_full_design": "50", "energy_now": "22"}.items():
        (bat / k).write_text(v + "\n")
    os.environ["SHELF_SYS"] = str(sysfs)
    ready = Path(os.environ["NETMOCK_TMP"]) / "upower.ready"
    mock = subprocess.Popen([sys.executable, str(HERE / "netmock/mock-upower.py"), "--history", "--ready", str(ready)])
    ui.wait_for(ready.exists, 10)
    pane("battery")
    ui.check("the level of the last 24 hours", find("Battery level of the last 24 hours*") is not None)
    shot("battery-day")
    box = find("Battery level of the last 24 hours*")
    g = ui.window("org.shelf.settings")
    ui.click(g[0] + box[0] + box[2] * 0.75, g[1] + box[1] - 75, 1.2) if box else None
    ui.check("usage of the last 10 days", find("Battery usage of the last 10 days*") is not None)
    shot("battery-days")
    mock.terminate()
    del os.environ["SHELF_SYS"]

if "speech" in PARTS:
    said = HOME / "speech.log"

    def log():
        return said.read_text() if said.exists() else ""
    pane("accessibility/voiceover")
    shot("voiceover")
    press("VoiceOver*")
    ui.check("the switch starts Orca", ui.wait_for(lambda: "orca --replace" in log(), 6), log())
    chord(63, 125, settle=1)    # Cmd+F5
    ui.check("Cmd+F5 ends it", ui.wait_for(lambda: "orca end" in log() and "voiceOver=false" in conf(), 6), log())
    pane("accessibility/speak")
    press("Speak selection*")
    shot("speak")
    ui.check("saved", ui.wait_for(lambda: "speakSelection=true" in conf(), 4))
    ui.quit_apps(APP)
    letter = HOME / "read.txt"
    letter.write_text("Read this aloud.\n")
    te = subprocess.Popen(["shelf-textedit", str(letter)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ui.window("read.txt", 15)
    time.sleep(2)
    chord(30, 29)               # select all
    time.sleep(1)
    chord(1, 56, settle=1)      # Opt+Esc
    ui.check("Opt+Esc speaks the selected text", ui.wait_for(lambda: "Read this aloud." in log(), 5), log())
    chord(1, 56, settle=1)
    ui.check("and stops", ui.wait_for(lambda: "--cancel" in log(), 5), log())
    te.terminate()

if "hover" in PARTS:
    pane("accessibility/zoom")
    press("Hover Text*", 2)
    ui.check("saved", ui.wait_for(lambda: "hoverText=true" in conf(), 4))

    def hover(x, y, name):
        ui.move(x, y, 0.5)
        held = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "move", str(int(x)), str(int(y)), "keydown", "125", "wait", "3500", "keyup", "125"])
        time.sleep(2)
        im = shot(name)
        texts = [n for _, _, n, _, _ in a11y.walk(a11y.app("shelf-shell", 2)) if n]
        held.wait()
        time.sleep(0.6)
        return im, texts
    g = ui.window("org.shelf.settings")
    _, texts = hover(g[0] + 340, g[1] + 83, "hover-settings")
    ui.check("the label under the pointer, large", any(t.startswith("Use keyboard shortcuts to zoom") for t in texts), [t for t in texts if len(t) > 12][:12])
    ui.check("gone with the key", not any(t.startswith("Use keyboard shortcuts") for _, _, t, _, _ in a11y.walk(a11y.app("shelf-shell", 2))))
    ui.quit_apps(APP)
    # Qt can't tell the lines of a text field apart: one line is shown, of several none rather than a wrong one
    for name, text, want in (("one.txt", "This is the only line.\n", True), ("three.txt", "The first line.\nThe second line is this.\nThe third line.\n", False)):
        letter = HOME / name
        letter.write_text(text)
        te = subprocess.Popen(["shelf-textedit", str(letter)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        g = ui.window(name, 15)
        time.sleep(2)
        _, texts = hover(g[0] + 60, g[1] + (43 if want else 57), f"hover-{name[:-4]}")
        said = [t for t in texts if "line" in t]
        ui.check(f"a text field: {name}", said == (["This is the only line."] if want else []), said)
        te.terminate()
        te.wait(10)
        time.sleep(1)

ui.quit_apps(APP)
for bad in ("TypeError", "ReferenceError", "Unable to assign"):
    p = Path(f"{ui.OUT}/settings-{MODE}.log")
    ui.check(f"no {bad} in Settings", not p.exists() or bad not in p.read_text())
ui.finish()
