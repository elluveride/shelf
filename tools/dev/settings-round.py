#!/usr/bin/env python3
"""Settings with real clicks and keys in the nested KWin: input sources (list, input menu, Ctrl+Space, lock screen), text highlight and
folder colour, zooming with Ctrl and the wheel, and VPNs of the mock NetworkManager with shelf-net-agent asking for the password.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots
  SHOT_APP_CMD='python3 tools/dev/settings-round.py dark [keyboard|colors|zoom|vpn]...' SHOT_APP_WAIT=200 SHOT_APP_EXITS=1 NETMOCK_VPN=1 NETMOCK_AGENT=1 \\
      SHELL_WRAP='env SHELF_SESSION=1' tools/dev/netmock/shots.sh build OUT dark-run-settings"""
import os
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
PARTS = sys.argv[2:] or ["keyboard", "colors", "zoom", "vpn"]
CONFIG = Path(os.environ["XDG_CONFIG_HOME"])
assert "/.config" not in str(CONFIG), CONFIG
CTRL, SPACE = 29, 57
APP = "shelf-settings"
app = None


def pane(name):
    global app
    if app:
        ui.quit_apps(APP)
        time.sleep(1)
    app = subprocess.Popen([APP, "--pane", name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    g = ui.window("org.shelf.settings", 20)
    assert g, "Settings has no window"
    time.sleep(2)


def find(text, role=None, wait=5):
    """A control's box: by its whole name, by its own text after the row's label ("Input Sources, Edit\u2026"), or with a * by the beginning."""
    end, last = time.time() + wait, None
    while True:
        a = a11y.app("ettings", 1)
        for _, r, n, _, box in a11y.walk(a) if a else []:
            if (n == text or n.endswith(", " + text) or (text.endswith("*") and n.startswith(text[:-1]))) and (r != "label" if role is None else r == role) and box[0] > 100 and box[2] > 0:
                if box == last:   # it stands still: a list being searched moves its rows
                    return box
                last = box
                break
        if time.time() > end:
            return None
        time.sleep(0.3)


def press(text, role=None, settle=0.7, wait=5):
    box = find(text, role, wait)
    ui.check(f"there is {text!r}", box is not None)
    if box:
        g = ui.window("org.shelf.settings", 2)
        ui.click(g[0] + box[0] + box[2] / 2, g[1] + box[1] + box[3] / 2, settle)
    return box


def read(name):
    p = CONFIG / name
    return p.read_text() if p.exists() else ""


def layout(method="getLayout", *args):
    r = subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.keyboard", "--object-path", "/Layouts", "--method", f"org.kde.KeyboardLayouts.{method}", *args],
                       capture_output=True, text=True).stdout
    return int(re.search(r"(\d+),?\)", r)[1]) if method == "getLayout" else r


def capture(name):
    return Image.open(ui.capture(f"{name}-{MODE}")).convert("RGB")


ui.hold_pointer()

if "keyboard" in PARTS:
    pane("keyboard")
    press("Edit\u2026")
    capture("settings-sources")
    press("Add\u2026")
    ui.type_text("russian")
    time.sleep(0.8)
    capture("settings-sources-add")
    press("Russian", "list item")
    press("Add")
    ui.check("Russian is in the list", ui.wait_for(lambda: "LayoutList=us,ru" in read("kxkbrc"), 10), read("kxkbrc"))
    ui.check("KWin has both", ui.wait_for(lambda: "Russian" in layout("getLayoutsList"), 10), layout("getLayoutsList"))
    press("U.S.", "list item")
    press("Remove")   # dimmed: Russian alone can't type a password
    ui.check("U.S. can't be removed", "LayoutList=us,ru" in read("kxkbrc"))
    press("Done")
    ui.quit_apps(APP)
    app = None
    time.sleep(1)
    box = a11y.find("shelf-shell", "Input menu, U.S.")
    ui.check("the input menu is in the menu bar", box is not None)
    if box:
        ui.click(box[0] + box[2] / 2, box[1] + box[3] / 2, 0.8)
        capture("input-menu")
        ui.shell("CloseAll")
    ui.check("U.S. first", layout() == 0)
    time.sleep(1)
    ui.pointer("keydown", CTRL, "key", SPACE, "keyup", CTRL)
    ui.check("Ctrl+Space changes it", ui.wait_for(lambda: layout() == 1, 3), layout())
    time.sleep(0.5)
    capture("input-russian")

    def locked(on):   # what KWin says when the screen locks; this one has no lock screen
        subprocess.run(["gdbus", "emit", "--session", "--object-path", "/ScreenSaver", "--signal", "org.freedesktop.ScreenSaver.ActiveChanged", str(on).lower()], check=True)
    locked(True)
    ui.check("the lock screen gets U.S.", ui.wait_for(lambda: layout() == 0, 3), layout())
    locked(False)
    ui.check("afterwards Russian is back", ui.wait_for(lambda: layout() == 1, 3), layout())
    ui.pointer("keydown", CTRL, "key", SPACE, "keyup", CTRL)
    ui.check("and back again", ui.wait_for(lambda: layout() == 0, 3), layout())

if "colors" in PARTS:
    pane("appearance")
    conf = CONFIG / "shelf/shell.conf"
    for key, name in (("Folder color", "folderColor"), ("Text highlight color", "highlight")):
        press(key + "*", None, 0.8)
        capture(f"settings-{name}-menu")
        ui.type_text("red")   # chooses by name, as in every menu
        time.sleep(0.3)
        ui.key(28, 0.8)
        ui.check(f"{key}: red is kept", ui.wait_for(lambda: f"{name}=red" in conf.read_text(), 3))
    capture("settings-appearance")
    ui.quit_apps(APP)
    app = None
    home = Path(os.environ["HOME"])
    for d in ("Documents", "Music", "Track"):
        (home / d).mkdir(exist_ok=True)
    finder = subprocess.Popen(["shelf-finder", str(home)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    g = ui.window("org.shelf.finder", 15)
    time.sleep(2)

    def folder_red(name):
        im = capture(name).crop((g[0] + 200, g[1] + 60, g[0] + g[2], g[1] + g[3]))
        return sum(1 for r, gr, b in im.resize((im.width // 3, im.height // 3)).get_flattened_data() if r > gr + 60 and r > b + 60)
    n = folder_red("finder-red")
    ui.check("Finder's folders are red", n > 200, n)
    new = conf.with_name("new")   # a new file in its place, as Settings writes it
    new.write_text(conf.read_text().replace("folderColor=red", "folderColor="))
    new.replace(conf)
    time.sleep(1.5)
    ui.check("and blue again while it is open", folder_red("finder-blue") < 30)
    finder.terminate()

if "zoom" in PARTS:
    pane("accessibility/zoom")
    ui.move(720, 400)

    KWIN = ["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Effects", "--method"]

    def scrolled(key=CTRL):   # a screenshot shows the desktop unzoomed, so KWin is asked
        ui.pointer("keydown", key, "wait", 60, "wheel", -15, 6, 30, "wait", 60, "keyup", key)
        time.sleep(1)
        on = "zoom" in subprocess.run(KWIN + ["org.freedesktop.DBus.Properties.Get", "org.kde.kwin.Effects", "activeEffects"], capture_output=True, text=True).stdout
        subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/component/kwin", "--method",
                        "org.kde.kglobalaccel.Component.invokeShortcut", "view_actual_size"], capture_output=True)
        time.sleep(1)
        return on
    d = scrolled()
    ui.check("Ctrl+wheel does nothing by itself", not d)
    box = find("Use scroll gesture with modifier keys to zoom")
    g = ui.window("org.shelf.settings", 2)

    def switch():
        ui.click(g[0] + g[2] - 48, g[1] + box[1] + box[3] / 2, 1)
        ui.move(720, 400)
    switch()
    capture("settings-zoom")
    ui.check("written", "PointerAxisGestureModifiers=Ctrl" in read("kwinrc"))
    d = scrolled()
    ui.check("on: it zooms", d)
    switch()
    d = scrolled()
    ui.check("off again: it doesn't", not d)

if "vpn" in PARTS:
    pane("network/vpn")
    capture("settings-vpn")

    def row(name):   # its switch, from the row's label
        press(name + ",*", "check box", 0.3)

    def says(text, wait=6):
        return find(text, None, wait) is not None
    row("Home")
    ui.check("WireGuard connects", says("Home, WireGuard \u00b7 Connected"))
    row("Dead End")
    ui.check("no answer is said", says("Dead End, The server didn*"))
    row("School")
    g = ui.window("shelf-net-agent", 6) or ui.window("netagent", 3)
    ui.check("the agent asks for the password", g is not None)
    time.sleep(0.8)
    ui.type_text("wrong")
    ui.key(28, 1.2)
    ui.check("a wrong one is said", says("School, The user name or password*"))
    row("School")
    time.sleep(2)
    capture("vpn-password")
    ui.type_text("rightpass")
    ui.key(28, 1)
    ui.check("the right one connects", says("School, OpenVPN \u00b7 Connected"))
    capture("settings-vpn-on")
    row("Home")
    ui.check("and off", says("Home, WireGuard \u00b7 Not Connected"))
    texts = "".join(p.read_text(errors="replace") for p in CONFIG.rglob("*") if p.is_file() and p.stat().st_size < 1 << 20)
    ui.check("the password is in no file of Shelf's", "rightpass" not in texts)

if app:
    ui.quit_apps(APP)
ui.finish()
