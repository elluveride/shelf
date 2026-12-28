#!/usr/bin/env python3
"""The shortcuts in the menu bar are the ones that work: reads what the shell draws in every menu a Shelf app exports, turns it
into the key keyd sends for it (keydmap.py) and asks the running app what that key does. Then a few for real, among them Ctrl+C
in Terminal, which has to go on interrupting the program. Nested:
  SHELL_WRAP='env SHELF_SESSION=1' SHOT_APP_CMD='python3 tools/dev/menu-shortcuts.py light' SHOT_APP_WAIT=300 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT light-run-keys"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import keydmap  # noqa: E402
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
subprocess.run(["bash", f"{ui.HERE}/uitree/build.sh", f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
os.environ.update(PATH=f"{PREFIX}/bin:" + os.environ["PATH"], QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE",
                  QT_QPA_GENERIC_PLUGINS="uitree", QT_PLUGIN_PATH=f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""))
META, CTRL, C, A, HOME, BACKSPACE = 125, 29, 46, 30, 102, 14
# taken by Shelf or KWin before the app sees them, and they do there what the menu says
ELSEWHERE = {"Emoji & Symbols": "the shell", "Minimize": "the shell", "Minimize All": "the shell", "Close All": "the shell", "Enter Full Screen": "Mission Control's script",
             "Exit Full Screen": "Mission Control's script", "Write with Jarvis…": "the shell", "Hide": "the shell", "Hide Others": "the shell",
             # keyd sends Shift+Home, Backspace for it (text fields delete to the start); Finder takes that Backspace: pressed for real below
             "Move to Trash": "Finder"}


def drawn(menu):
    """[(name, shortcut)] of the menu bar's menu number `menu`, submenus left out"""
    ui.shell("OpenMenuAt", menu)
    time.sleep(0.7)
    rows = [(n, node.get_description() or "") for node, role, n, *_ in a11y.walk(a11y.app("shelf-shell", 5)) if role == "menu item" and n]
    return rows


def app_keys(binary):
    r = subprocess.run(["gdbus", "call", "--session", "--dest", f"org.shelf.UiTree.{binary.replace('-', '_')}", "--object-path", "/UiTree",
                        "--method", "org.shelf.UiTree.Shortcuts"], capture_output=True, text=True, check=True)
    text = r.stdout.strip()[2:-3].replace("\\'", "'").replace("\\\\", "\\")
    return json.loads(text)


def grabbed():
    """{(mods, key): name} of the global shortcuts, which come before the app"""
    import dbus
    bus = dbus.SessionBus()
    out = {}
    accel = bus.get_object("org.kde.kglobalaccel", "/kglobalaccel")
    names = {0x02000000: "Shift", 0x04000000: "Ctrl", 0x08000000: "Alt", 0x10000000: "Meta"}
    for path in dbus.Interface(accel, "org.kde.KGlobalAccel").allComponents():
        for info in dbus.Interface(bus.get_object("org.kde.kglobalaccel", path), "org.kde.kglobalaccel.Component").allShortcutInfos():
            for code in info[6]:
                code = int(code)
                key = code & 0x01FFFFFF
                if 0x20 < key < 0x7F:
                    out[(frozenset(n for b, n in names.items() if code & b), chr(key).lower())] = str(info[1])
    return out


def plain(s):
    return re.sub(r"&(.)", r"\1", s).replace("…", "").strip()


txt, pic = home / "keys.txt", home / "keys.png"
txt.write_text("some text\n")
Image.new("RGB", (300, 200), "#48a").save(pic)
taken = grabbed()
ui.hold_pointer()
for binary, app, args, match in (("shelf-terminal", "org.shelf.terminal", ["-e", "cat"], "org.shelf.terminal"), ("shelf-textedit", "org.shelf.textedit", [str(txt)], "keys.txt"),
                                 ("shelf-preview", "org.shelf.preview", [str(pic)], "keys.png"), ("shelf-finder", "org.shelf.finder", [str(home)], "org.shelf.finder")):
    p = subprocess.Popen([binary, *args], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    up = ui.window(match, 25)
    ui.check(f"{binary}: window", up)
    if not up:
        continue
    time.sleep(2)
    keys = app_keys(binary)
    wrong, right, said = [], 0, {}
    for menu in range(2, 9):
        rows = drawn(menu)
        if menu == 3:
            ui.capture(f"{MODE}-keys-{binary}-edit")
        ui.shell("CloseAll")
        time.sleep(0.4)
        if not rows or rows == said.get(menu - 1):
            break
        said[menu] = rows
        for name, shown in rows:
            if not shown:
                continue
            chord = keydmap.sends(shown, app)
            hits = [k for k in keys if chord and any(keydmap.qt(q) == chord for q in k["keys"])]
            named = [k for k in hits if k["name"] in ("Shortcut", "QShortcut") or plain(k["name"]) == plain(name)]
            other = taken.get((frozenset(chord[0]), chord[1])) if chord else None
            if other and name not in ELSEWHERE:
                wrong.append(f"{name} {shown}: taken by “{other}”")
            elif not named and name not in ELSEWHERE:
                wrong.append(f"{name} {shown} -> {chord}: {[k['name'] for k in hits] or 'nothing listens'}")
            else:
                right += 1
    ui.check(f"{binary}: every shortcut in its menus works", right > 5 and not wrong, wrong or right)
    print(f"     {binary}: {right} right; " + " ".join(f"{n} {s}" for rows in said.values() for n, s in rows if s)[:1500], flush=True)
    if binary == "shelf-terminal":
        ui.check("Terminal's Copy is ⌘C", ("Copy", "⌘C") in said.get(3, []), said.get(3))
    p.terminate()
    p.wait(10)
    time.sleep(1)

# what keyd sends for Cmd+Backspace moves Finder's selection to the Trash
box = home / "box"
box.mkdir()
(box / "old.txt").write_text("old")
p = subprocess.Popen(["shelf-finder", str(box)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ui.window("org.shelf.finder", 25)
time.sleep(2.5)
ui.pointer("keydown", CTRL, "key", A, "keyup", CTRL)
time.sleep(0.6)
ui.pointer("keydown", ui.SHIFT, "key", HOME, "keyup", ui.SHIFT, "key", BACKSPACE)
gone = ui.wait_for(lambda: not (box / "old.txt").exists(), 6)
ui.capture(f"{MODE}-keys-trash")
ui.check("Move to Trash's key moves to the Trash", gone, os.listdir(box))
p.terminate()
time.sleep(1)

# Ctrl+C in Terminal still interrupts; Cmd+C doesn't
mark = home / "interrupted"
p = subprocess.Popen(["shelf-terminal", "-e", "bash", "-c", f"trap 'echo yes > {mark}; exit' INT; while :; do sleep 0.1; done"])
ui.window("org.shelf.terminal", 20)
time.sleep(2)
ui.pointer("keydown", META, "key", C, "keyup", META)
time.sleep(1)
ui.check("Cmd+C leaves the program alone", not mark.exists())
ui.pointer("keydown", CTRL, "key", C, "keyup", CTRL)
time.sleep(1.5)
ui.check("Ctrl+C interrupts it", mark.exists())
p.terminate()
ui.finish()
