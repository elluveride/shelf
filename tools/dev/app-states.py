#!/usr/bin/env python3
"""Every Shelf app in the states nobody looks at: first launch, empty, broken file, offline, service missing.
One picture per state (<mode>-<state>.png, cropped to the window) for looking at; the checks only prove that a window came up.
  export HOME=<empty dir> UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>; unset XDG_DATA_HOME XDG_CACHE_HOME
  APP_STATES="finder settings" SHOT_APP_CMD='python3 tools/dev/app-states.py' SHOT_APP_WAIT=900 SHOT_APP_EXITS=1 \\
      tools/dev/kwin-shot.sh build OUT dark-run-states light-run-states
APP_STATES: state names or their beginnings; empty = all. "Offline" is a system bus that isn't there (no NetworkManager,
BlueZ, polkit, PackageKit), a proxy nobody answers and tools that don't exist: nothing of the real machine is asked."""
import os
import pwd
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

HOME = os.environ["HOME"]
assert os.path.realpath(HOME) != os.path.realpath(pwd.getpwuid(os.getuid()).pw_dir), "needs a throwaway HOME"
SHOT = os.path.dirname(os.environ["XDG_RUNTIME_DIR"].rstrip("/"))
BIN = f"{SHOT}/prefix/bin"
MODE = "light" if "[light" in open(f"{SHOT}/config/shelf/shell.conf").read() or os.path.exists(f"{SHOT}/shell-light-run-states.log") else "dark"
WANT = os.environ.get("APP_STATES", "").split()
OFF = {"DBUS_SYSTEM_BUS_ADDRESS": "unix:path=/nonexistent", "http_proxy": "http://127.0.0.1:9", "https_proxy": "http://127.0.0.1:9",
       "SHELF_SETTINGS_TOOL_DIR": f"{HOME}/no-tools", "SHELF_AGENT_CLAUDE": "/nonexistent/claude", "SHELF_APPSTORE_OFFLINE": "1",
       "FLATPAK_USER_DIR": f"{HOME}/flatpak-user", "FLATPAK_SYSTEM_DIR": f"{HOME}/flatpak-system", "FLATPAK_CONFIG_DIR": f"{HOME}/flatpak-config"}
F = f"{HOME}/States"


def files():
    shutil.rmtree(F, ignore_errors=True)
    os.makedirs(f"{F}/Empty Folder")
    os.makedirs(f"{F}/One/Inside")
    os.makedirs(f"{HOME}/no-tools", exist_ok=True)
    for name, data in {"Broken.png": b"not a picture", "Broken.pdf": b"%PDF-1.4 broken", "Empty.txt": b"", "Broken.mp4": b"no film",
                       "Unknown.xyz": os.urandom(5000), "Notes.txt": b"Tempo run, 6:15 AM\n", "Broken.docx": b"PK broken"}.items():
        open(f"{F}/{name}", "wb").write(data)


SEARCH = "zzqqxx"
# name -> (command, app id, what to do before the picture)
STATES = {
    "finder-first": ("shelf-finder", "org.shelf.finder"),
    **{f"finder-empty-{v}": (f"shelf-finder --view {v} '{F}/Empty Folder'", "org.shelf.finder") for v in ("icons", "list", "columns", "gallery")},
    "finder-missing": (f"shelf-finder '{F}/Gone'", "org.shelf.finder"),
    "finder-denied": ("shelf-finder /root", "org.shelf.finder"),
    "finder-trash": ("shelf-finder trash:/", "org.shelf.finder"),
    "finder-noresults": (f"shelf-finder '{F}'", "org.shelf.finder", lambda w: (ui.pointer("keydown", 29, "key", 33, "keyup", 29), time.sleep(.6), ui.type_text(SEARCH), time.sleep(2))),
    "finder-server": ("shelf-finder smb://192.0.2.1/share", "org.shelf.finder"),
    "finder-info": (f"shelf-finder --info '{F}/Empty.txt'", "org.shelf.finder"),
    "preview-first": ("shelf-preview", "org.shelf.preview"),
    "preview-brokenimage": (f"shelf-preview '{F}/Broken.png'", "org.shelf.preview"),
    "preview-brokenpdf": (f"shelf-preview '{F}/Broken.pdf'", "org.shelf.preview"),
    "preview-missing": (f"shelf-preview '{F}/Gone.png'", "org.shelf.preview"),
    "quicklook-brokenimage": (f"shelf-quicklook '{F}/Broken.png'", "org.shelf.quicklook"),
    "quicklook-brokenpdf": (f"shelf-quicklook '{F}/Broken.pdf'", "org.shelf.quicklook"),
    "quicklook-brokenvideo": (f"shelf-quicklook '{F}/Broken.mp4'", "org.shelf.quicklook"),
    "quicklook-emptytext": (f"shelf-quicklook '{F}/Empty.txt'", "org.shelf.quicklook"),
    "quicklook-unknown": (f"shelf-quicklook '{F}/Unknown.xyz'", "org.shelf.quicklook"),
    "quicklook-missing": (f"shelf-quicklook '{F}/Gone.txt'", "org.shelf.quicklook"),
    "quicklook-folder": (f"shelf-quicklook '{F}/Empty Folder'", "org.shelf.quicklook"),
    "calculator-first": ("shelf-calculator", "org.shelf.calculator"),
    "calculator-error": ("shelf-calculator", "org.shelf.calculator", lambda w: (ui.pointer("key", 2, "key", 53, "key", 11, "key", 28), time.sleep(.4))),
    "calculator-long": ("shelf-calculator", "org.shelf.calculator", lambda w: (ui.type_text("987654321987654321"), time.sleep(.3))),
    "terminal-first": ("shelf-terminal", "org.shelf.terminal"),
    "terminal-badcommand": ("shelf-terminal -e /nonexistent/program", "org.shelf.terminal"),
    **{f"appstore-{p}": (f"shelf-appstore --standalone --page {a}", "org.shelf.appstore") for p, a in
       {"first": "discover", "create": "create", "categories": "categories", "updates": "updates", "search": f"search:{SEARCH}", "app": "app:org.example.Gone"}.items()},
    "activity-first": ("shelf-activity-monitor", "org.shelf.activity-monitor"),
    "activity-noresults": ("shelf-activity-monitor", "org.shelf.activity-monitor", lambda w: (ui.pointer("keydown", 29, "key", 33, "keyup", 29), time.sleep(.5), ui.type_text(SEARCH), time.sleep(1.5))),
    **{f"settings-{p.replace('/', '-')}": (f"shelf-settings --pane {p}", "org.shelf.settings") for p in
       ("wifi", "bluetooth", "network", "battery", "general", "general/about", "general/storage", "general/datetime", "general/language", "general/update",
        "general/login", "general/sharing", "general/startup", "accessibility", "jarvis", "displays", "menubar", "spotlight", "notifications", "sound",
        "focus", "lock-screen", "privacy", "privacy/camera", "users", "keyboard", "keyboard/shortcuts", "mouse", "printers", "trackpad", "displays/nightshift")},
    "settings-noresults": ("shelf-settings", "org.shelf.settings", lambda w: (ui.click(w[0] + 110, w[1] + 62), ui.type_text(SEARCH), time.sleep(.8))),
    "jarvis-first": ("shelf-jarvis", "org.shelf.jarvis"),
    "jarvis-noresults": ("shelf-jarvis", "org.shelf.jarvis", lambda w: (ui.click(w[0] + 110, w[1] + 62), ui.type_text(SEARCH), time.sleep(.8))),
    "jarvis-asked": ("shelf-jarvis --ask 'What is on my calendar?'", "org.shelf.jarvis", lambda w: time.sleep(3)),
    "screenshot-first": ("shelf-screenshot", ""),
}


def shoot(name, cmd, app, act=None):
    p = subprocess.Popen(["bash", "-c", f"exec {BIN}/{cmd}"], env=os.environ | OFF | {"QT_FORCE_STDERR_LOGGING": "1"}, cwd=HOME,
                         stdout=open(f"{ui.OUT}/{MODE}-{name}.log", "w"), stderr=subprocess.STDOUT, start_new_session=True)
    try:
        w = ui.window(app, wait=8) if app else [0, 0, 1440, 900]
        time.sleep(2.2)
        if app and w:
            w = ui.window(app, wait=2)
        ui.check(name, w or p.poll() is not None, w or f"no window, exit {p.poll()}")
        if act and w:
            act(w)
        path = ui.capture(f"{MODE}-{name}")
        if app and w:
            from PIL import Image
            x, y, ww, h = w
            Image.open(path).convert("RGB").crop((max(0, x - 24), max(0, y - 24), x + ww + 24, y + h + 24)).save(path)
    finally:
        try:
            os.killpg(p.pid, 9)
        except ProcessLookupError:
            pass
        p.wait()
        time.sleep(.6)


files()
ui.hold_pointer()
for state, spec in STATES.items():
    if not WANT or any(state.startswith(w) for w in WANT):
        shoot(state, *spec)
ui.finish()
