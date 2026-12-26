#!/usr/bin/env python3
"""Every app and shell panel by keyboard alone and as a screen reader sees it: Tab through all of it (each stop needs a name), and
every control on screen needs a role and a name. Writes one <app>.txt per window with what was found. Run like apps-round-e2e.py;
  A11Y="calculator finder" picks windows. SHELL_WRAP has to start the shell with QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402
from a11y import Atspi  # noqa: E402
from PIL import Image  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
want = os.environ.get("A11Y", "").split()
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
# it opens the Restart question, which answers itself after a minute: without a system bus that can't reach the real logind
assert "nonexistent" in os.environ.get("DBUS_SYSTEM_BUS_ADDRESS", ""), "start the whole harness with DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"],
                  DBUS_SYSTEM_BUS_ADDRESS="unix:path=/nonexistent", SHELF_APPSTORE_OFFLINE="1")
docs = home / "Documents"
(docs / "Meets").mkdir(parents=True, exist_ok=True)
(docs / "Plan.txt").write_text("Easy miles\n")
Image.new("RGB", (300, 200), "#4477aa").save(docs / "Track.png")

APPS = {
    "calculator": ("shelf-calculator", [], "org.shelf.calculator"), "calculator-scientific": ("shelf-calculator", ["--mode", "scientific"], "org.shelf.calculator"),
    "finder": ("shelf-finder", [str(docs)], "org.shelf.finder"), "settings": ("shelf-settings", ["--pane", "appearance"], "org.shelf.settings"),
    "settings-sound": ("shelf-settings", ["--pane", "sound"], "org.shelf.settings"), "settings-users": ("shelf-settings", ["--pane", "users"], "org.shelf.settings"), "appstore": ("shelf-appstore", ["--standalone"], "org.shelf.appstore"),
    "jarvis": ("shelf-jarvis", [], "org.shelf.jarvis"), "preview": ("shelf-preview", ["--markup", str(docs / "Track.png")], "org.shelf.preview"),
    "textedit": ("shelf-textedit", [str(docs / "Plan.txt")], "org.shelf.textedit"), "terminal": ("shelf-terminal", [], "org.shelf.terminal"),
    "activity": ("shelf-activity-monitor", [], "org.shelf.activitymonitor"), "quicklook": ("shelf-quicklook", [str(docs / "Track.png")], "org.shelf.quicklook"),
    "screenshot": ("shelf-screenshot", [], None), "setup": ("shelf-setup-assistant", ["--page", "appearance"], "org.shelf.setup"),
}
PANELS = {"cc": ("ToggleControlCenter",), "nc": ("ToggleNotificationCenter",), "spotlight": ("ShowSpotlight", "Calc"), "apps": ("ToggleApps",),
          "apple-menu": ("OpenMenu", "apple"), "restart": ("Session", "restart")}


def label(t):
    return f"{t[1]} '{t[2]}' {t[4]}"


def look(name, at, shot, stops=70, before=()):
    """at: the AT-SPI name of the application; before: what it showed already (the shell's other surfaces)"""
    lines = []
    all_ = [t for t in a11y.controls(at) if label(t) not in before]
    nameless = [label(t) for t in all_ if not t[2].strip() and t[1] not in ("text", "entry", "editable text", "filler", "panel", "frame", "scroll pane", "list", "terminal", "table cell", "scroll bar") and t[4][2] > 0]
    lines += ["CONTROLS"] + [label(t) for t in all_]
    way, seen = [], []
    for i in range(stops):
        ui.key(ui.TAB, 0.12)
        f = a11y.focused(at)
        s = label(f) if f else "(nothing)"
        way.append(s)
        if i == 2 and shot:
            ui.capture(f"a11y-{name}-{mode}")
        if i > 3 and (way[-2], s) in seen:   # once round
            break
        seen.append((way[-2] if i else "", s))
    lines += ["TAB"] + way
    Path(f"{ui.OUT}/a11y-{name}.txt").write_text("\n".join(lines) + "\n")
    named = {w for w in way if w != "(nothing)"}
    dumb = [w for w in named if "''" in w]
    if name in ("textedit", "terminal"):     # Tab is typed there; Ctrl+F5 goes to the toolbar, where there is one
        dumb = []
    can = {label(t) for t in all_ if t[4][2] > 0 and t[3].contains(Atspi.StateType.ENABLED) and t[1] in ("push button", "button", "check box", "push button menu", "slider", "combo box", "toggle button", "radio button")}
    missed = sorted(w for w in can - named if not any(x in w for x in ("'Close'", "'Minimize'", "'Zoom'")))
    ui.check(f"{name}: every control has a name", not nameless, f"{len(all_)} controls; nameless: {nameless[:6]}")
    ui.check(f"{name}: Tab goes round", len(named) >= 1 and not dumb, f"{len(named)} stops, {len(missed)} buttons not reached {missed[:5]}; nameless stops {dumb[:5]}")


ui.hold_pointer()
time.sleep(3)
for name, (exe, args, app) in APPS.items():
    if want and name not in want:
        continue
    log = open(f"{ui.OUT}/a11y-{name}.log", "w")
    p = subprocess.Popen([exe, *args], stdout=log, stderr=log)
    if app:
        g = ui.window(app, 12)
        ui.check(f"{name} opens", g is not None, g)
    time.sleep(2.5)
    try:
        look(name, "creenshot" if name == "screenshot" else exe, True)
    except Exception as e:  # noqa: BLE001: the next app still tells something
        ui.check(name, False, repr(e))
    p.terminate()
    try:
        p.wait(4)
    except subprocess.TimeoutExpired:
        p.kill()
    time.sleep(0.5)
for name, call in PANELS.items():
    if want and name not in want:
        continue
    try:
        before = [label(t) for t in a11y.controls("shelf-shell")]
        ui.shell(*call)
        time.sleep(1.5)
        look(name, "shelf-shell", True, 70, before)
    except Exception as e:  # noqa: BLE001
        ui.check(name, False, repr(e))
    if call[0] == "Session":
        ui.key(ui.ESC, 1)
        left = [label(t) for t in a11y.controls("shelf-shell") if t[2] in ("Restart", "Cancel")]
        ui.check(f"{name}: Escape cancels", not left, left)
    ui.shell("CloseAll")
    time.sleep(0.8)
if not want or "finder-menu" in want:   # the "…" menu of the toolbar without a pointer, and what a screen reader is told on the way
    f = subprocess.Popen(["shelf-finder", str(docs)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ui.window("org.shelf.finder", 12)
    time.sleep(1.5)
    ui.type_text("plan")
    time.sleep(1.2)
    for _ in range(20):
        ui.key(ui.TAB, 0.12)
        t = a11y.focused("shelf-finder")
        if t and t[2] in ("Actions", "More", "Action"):
            break
    print("     focus on", label(t) if t else None)
    ui.key(57, 0.8)
    ui.type_text("dup")
    ui.capture(f"a11y-finder-menu-{mode}")
    t = a11y.focused("shelf-finder")
    ui.check("finder-menu: the row is announced", t is not None and t[2] == "Duplicate", label(t) if t else None)
    ui.key(ui.RETURN, 1.5)
    ui.check("finder-menu: Return does it", (docs / "Plan copy.txt").exists(), sorted(x.name for x in docs.iterdir()))
    f.terminate()
    f.wait(5)
if not want or "dock" in want:     # Ctrl+F3
    ui.pointer("keydown", 29, "key", 61, "keyup", 29)
    time.sleep(0.8)
    ui.capture(f"a11y-dock-{mode}")
    for _ in range(2):
        ui.key(106)
    ui.type_text("c")                # Calculator, by its first letter
    ui.capture(f"a11y-dock-c-{mode}")
    ui.key(ui.RETURN, 2)
    ui.check("dock: Return opens the tile the keys are on", ui.window("org.shelf.calculator", 8) is not None, ui.active_window())
    ui.type_text("12")
    ui.check("dock: the keyboard is the app's again", "alculator" in ui.active_window(), ui.active_window())
    ui.quit_apps("shelf-calculator")
ui.finish()
