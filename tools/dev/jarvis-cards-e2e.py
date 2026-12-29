#!/usr/bin/env python3
"""The rich cards in Spotlight's answer card and in the Jarvis app, the app's "+" button, and Jarvis' window, weather, reminder, calendar and note tools on the real KWin and shell of a nested session,
with the mock Messages API (no account, no network: the forecast is a recorded one, put where the Weather widget keeps its last):
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> SHELL_WRAP="python3 tools/dev/jarvis-cards-e2e.py seed bash tools/dev/jarvis-wrap.sh"
  SHOT_APP_CMD='python3 tools/dev/jarvis-cards-e2e.py light' SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT light-run-cards"""
import json
import os
import subprocess
import sys
import time
from datetime import date, datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"

if MODE == "seed":      # before the shell starts, then on to it
    place = {"version": 1, "name": "Phoenix", "region": "Arizona, United States", "timezone": "America/Phoenix", "latitude": 33.448, "longitude": -112.074}
    f = json.loads((HERE.parents[1] / "shell/tests/data/open-meteo-forecast-phoenix.json").read_text())
    local = datetime.fromtimestamp(time.time() + f["utc_offset_seconds"], timezone.utc)
    days = (local.date() - date.fromisoformat(f["daily"]["time"][0])).days
    move = lambda t: (date.fromisoformat(t[:10]).fromordinal(date.fromisoformat(t[:10]).toordinal() + days)).isoformat() + t[10:]  # noqa: E731
    for part in ("hourly", "daily"):
        f[part]["time"] = [move(t) for t in f[part]["time"]]
    f.pop("current", None)
    us = (os.environ.get("LC_ALL") or os.environ.get("LC_MEASUREMENT") or os.environ.get("LANG", "")).startswith("en_US")
    for d, name, what in ((os.environ["XDG_CONFIG_HOME"], "weather.json", place),
                          (os.environ["XDG_CACHE_HOME"], "weather.json", {"version": 1, "location": "33.448,-112.074", "fahrenheit": us,
                           "fetched": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"), "forecast": f})):
        os.makedirs(f"{d}/shelf", exist_ok=True)
        Path(f"{d}/shelf/{name}").write_text(json.dumps(what))
    os.execvp(sys.argv[2], sys.argv[2:])

sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ.update(PATH=f"{PREFIX}/bin:" + os.environ["PATH"], QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PLASMA_INTEGRATION_USE_PORTAL="1")
CTRL = 29


def glass(method, *args):
    r = subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/ShelfGlass", "--method", f"org.shelf.Glass.{method}", *args],
                       capture_output=True, text=True)
    return r.stdout.strip()


def windows():
    text = glass("ListWindows")
    return json.loads(eval(text)[0]) if text else []


def spots(role=None):
    """[(name, role, description, checked, centre on the screen)] of what the Jarvis window shows"""
    g = ui.window("jarvis", 5)
    out = []
    for node, r, name, *_ in a11y.walk(a11y.app("shelf-jarvis", 5)):
        if role and r != role:
            continue
        e = node.get_extents(1)      # relative to the window
        out.append((name, r, node.get_description() or "", node.get_state_set().contains(4), (g[0] + e.x + e.width / 2, g[1] + e.y + e.height / 2)))
    return out


def spot(name, wait=10, role=None):
    end = time.time() + wait
    while True:
        hit = next((s for s in spots(role) if name.lower() in (s[0] or "").lower()), None)
        if hit or time.time() > end:
            return hit
        time.sleep(0.4)


def ask(text, fresh=True):
    if fresh:
        ui.pointer("keydown", CTRL, "key", 49, "keyup", CTRL)
        time.sleep(0.6)
    ui.type_text(text)
    ui.key(ui.RETURN, 2.5)


def dark():
    return "true" in subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Shell", "--object-path", "/Shell", "--method", "org.shelf.Shell.IsDark"],
                                    capture_output=True, text=True).stdout


ui.hold_pointer()
(home / "Documents").mkdir(exist_ok=True)
(home / "Documents/lab.txt").write_text("notes")
term = subprocess.Popen(["shelf-terminal", "-e", "cat"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ui.window("org.shelf.terminal", 20)
edit = subprocess.Popen(["shelf-textedit", str(home / "Documents/lab.txt")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ui.window("lab.txt", 20)
time.sleep(1.5)

# the tools' way to KWin
rows = windows()
ui.check("KWin lists the windows, front one first", len(rows) == 2 and rows[0]["active"] and "textedit" in rows[0]["app"], rows)
wid = next((w["id"] for w in rows if "terminal" in w["app"]), "")
at = lambda: json.loads(ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('terminal')) "  # noqa: E731
                                   "print(JSON.stringify([w.frameGeometry.x, w.frameGeometry.y, w.frameGeometry.width, w.frameGeometry.height, w.minimized]))").splitlines()[-1])
start = at()
for action, right in (("left", lambda g: g[0] < 12 and 700 < g[2] <= 720), ("quarters", lambda g: g[0] < 12 and g[3] < 460), ("fill", lambda g: g[2] > 1420),
                      ("minimize", lambda g: g[4]), ("center", lambda g: abs(g[0] + g[2] / 2 - 720) < 2)):
    before = eval(glass("ArrangeWindow", wid, action) or "('',)")[0]
    time.sleep(1.2)
    now = at()
    ui.check(f"{action} puts it there", before != "" and right(now), now)
    glass("PutWindowsBack", before)
    time.sleep(1.2)
    ui.check(f"{action}: Undo puts it back", at() == start, (at(), start))
ui.check("an unknown id or action is refused", glass("ArrangeWindow", wid, "explode") == "('',)" and glass("ArrangeWindow", "nope", "left") == "('',)")


# ---- Spotlight's answer card: the same cards on its glass
def on_card(name, role=None, wait=10):
    """(name, checked, centre) of a control on Spotlight's surface, which covers the screen"""
    end = time.time() + wait
    while True:
        for node, r, n, states, b in a11y.walk(a11y.app("shelf-shell", 5)):
            if name.lower() in n.lower() and (role is None or r == role) and b[2] > 0 and b[0] >= 500 and b[0] + b[2] <= 940:
                return n, states.contains(4), (b[0] + b[2] / 2, b[1] + b[3] / 2)
        if time.time() > end:
            return None
        time.sleep(0.4)


def spotlight(text):
    ui.shell("CloseAll")
    time.sleep(0.8)
    ui.shell("ShowJarvis", text)
    time.sleep(3)


SPOTLIT = lambda: on_card("Ask a follow-up", wait=0) is not None  # noqa: E731
spotlight("how is the weather")
s = on_card("Weather in Phoenix")
ui.check("Spotlight, weather: the widget's place and forecast", s is not None, s)
ui.capture(f"{MODE}-spotlight-weather")

spotlight("which windows are open")
s = on_card("Terminal", "push button", 6) or on_card("Terminal", "button", 2)
ui.check("Spotlight, windows: a row for the Terminal", s is not None, s)
ui.capture(f"{MODE}-spotlight-windows")
if s:
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('textedit')) workspace.activeWindow = w")
    ui.click(*s[2], 1.5)
    ui.check("Spotlight, a click brings it forward and Spotlight goes", "terminal" in str(ui.active_window()).lower() and not SPOTLIT(), ui.active_window())

spotlight("remind me")
s = on_card("Call the dentist", "check box")
ui.check("Spotlight, reminder: a circle to tick off", s is not None and not s[1], s)
if s:
    ui.click(*s[2], 1.2)
    s = on_card("Call the dentist", "check box")
    ui.check("Spotlight, ticked, and the card stays", s is not None and s[1] and SPOTLIT(), s)
    ui.key(ui.TAB, 0.3)
    ui.key(57, 1.2)         # Space
    s = on_card("Call the dentist", "check box")
    ui.check("Spotlight, Tab and Space take the tick back", s is not None and not s[1], s)
    ui.capture(f"{MODE}-spotlight-reminder")
    ui.key(ui.ESC, 1.2)
    ui.check("Spotlight, Escape on a row closes it", not SPOTLIT())

was = dark()
spotlight("night look please")
s = on_card("Dark Mode", "check box")
ui.check("Spotlight, Dark Mode: a switch that says on", dark() and s is not None and s[1], (dark(), s))
if s:
    ui.click(*s[2], 1.5)
    s = on_card("Dark Mode", "check box")
    ui.check("Spotlight, the switch turns it off", not dark() and s is not None and not s[1], s)
    ui.capture(f"{MODE}-spotlight-switch-off")
    ui.click(*s[2], 1.5)
    ui.capture(f"{MODE}-spotlight-switch-on")
ui.shell("SetDark", "true" if was else "false")
time.sleep(1)

spotlight("find my lab notes")
s = on_card("lab.txt")
ui.check("Spotlight, files: found", s is not None, s)
ui.capture(f"{MODE}-spotlight-files")

# the calendar: added at once with Undo; what it says is outside content, so after a look at it the same thing asks
spotlight("practice please")
s = on_card("Track practice")
ui.check("Spotlight, calendar: an event is added, with Undo", s is not None and on_card("Reminder", wait=0) is None and on_card("dd this event", wait=0) is None, s)
ui.capture(f"{MODE}-spotlight-event")
spotlight("my calendar")
s = on_card("Track practice")
ui.check("Spotlight, calendar: listed", s is not None, s)
ui.type_text("practice please")
ui.key(ui.RETURN, 3)
ui.capture(f"{MODE}-spotlight-event-asks")
ui.check("Spotlight, calendar: once it was read, adding asks", on_card("Allow", wait=3) is not None)
ui.key(ui.ESC, 2)
spotlight("my calendar")
ui.check("Spotlight, calendar: Escape added nothing", on_card("Track practice") is not None and
         sum("Track practice" == n for _, _, n, _, b in a11y.walk(a11y.app("shelf-shell", 5)) if b[2] > 0) == 1)

# notes: real files, in this throwaway home
note = home / "Documents/Notes/Shopping.txt"
spotlight("jot it down")
s = on_card("Shopping", "push button", 6) or on_card("Shopping", "button", 2)
ui.check("Spotlight, notes: written as a file", s is not None and note.read_text() == "Milk\nEggs\n", s)
spotlight("jot it down")
ui.check("Spotlight, notes: the second is a file of its own", on_card("Shopping 2") is not None and note.read_text() == "Milk\nEggs\n" and (note.parent / "Shopping 2.txt").is_file())
spotlight("my notes")
s = on_card("Shopping 2")
ui.check("Spotlight, notes: listed", s is not None, s)
ui.capture(f"{MODE}-spotlight-notes")
if s:
    ui.click(*s[2], 1)
    ui.check("Spotlight, notes: a click opens the note", ui.window("Shopping 2", 15) is not None and not SPOTLIT())
    time.sleep(1)
    ui.capture(f"{MODE}-spotlight-note-open")
    ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('Shopping 2')) w.closeWindow()")
    time.sleep(1)
spotlight("drop the note")
ui.check("Spotlight, notes: deleting asks", on_card("Allow", wait=4) is not None)
ui.capture(f"{MODE}-spotlight-note-delete")
ui.key(ui.ESC, 2)
ui.check("Spotlight, notes: Escape keeps it", note.is_file())
ui.shell("CloseAll")
time.sleep(1)

# the file panel comes from the real portal; Qt looks for it when the app starts
portal = subprocess.Popen(["bash", str(HERE / "portal-e2e.sh"), ui.BUILD, "none"], start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                          env=dict(os.environ, PORTAL_LOG="/dev/null"))
VERSION = ["gdbus", "call", "--session", "--dest", "org.freedesktop.portal.Desktop", "--object-path", "/org/freedesktop/portal/desktop",
           "--method", "org.freedesktop.DBus.Properties.Get", "org.freedesktop.portal.FileChooser", "version"]
ui.check("the portal is up", ui.wait_for(lambda: subprocess.run(VERSION, capture_output=True).returncode == 0, 25))
app = subprocess.Popen(["shelf-jarvis"], cwd=home / "Documents", stdout=open(f"{ui.OUT}/jarvis.log", "w"), stderr=subprocess.STDOUT)
ui.window("jarvis", 20)
time.sleep(2)

ask("how is the weather")
s = spot("Weather in Phoenix")
ui.check("weather: the widget's place and forecast on a card", s is not None, s)
ui.capture(f"{MODE}-card-weather")

ask("which windows are open")
s = spot("Terminal", role="push button") or spot("Terminal", role="button")
ui.check("windows: a row for the Terminal", s is not None, s)
ui.capture(f"{MODE}-card-windows")
if s:
    ui.click(*s[4], 1.2)
    ui.check("a click brings it forward", "terminal" in str(ui.active_window()).lower(), ui.active_window())
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('jarvis')) workspace.activeWindow = w")
    time.sleep(0.8)

ask("remind me")
s = spot("Call the dentist", role="check box")
ui.check("reminder: a circle to tick off", s is not None and not s[3], s)
ui.capture(f"{MODE}-card-reminder")
if s:
    ui.click(*s[4], 1.2)
    s = spot("Call the dentist", role="check box")
    ui.check("ticked", s is not None and s[3], s)

was = dark()
ask("night look please")
time.sleep(1)
s = spot("Dark Mode", role="check box")
ui.check("Dark Mode: on, with a switch that says so", dark() and s is not None and s[3], (dark(), s))
ui.capture(f"{MODE}-card-switch")
if s:
    ui.click(*s[4], 1.5)
    ui.check("the switch turns it off", not dark())
if was:
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Shell", "--object-path", "/Shell", "--method", "org.shelf.Shell.SetDark", "true"], stdout=subprocess.DEVNULL)
    time.sleep(1)

ask("find my lab notes")
s = spot("lab.txt", role="push button") or spot("lab.txt", role="button")
ui.check("files: found, with its folder", s is not None and s[2].endswith("Documents"), s)
ui.capture(f"{MODE}-card-files")

ask("my calendar")
s = spot("Track practice")
ui.check("calendar: on a card in the app", s is not None and "15:00" in s[2] and "North field" in s[2], s)
ui.capture(f"{MODE}-card-events")
ask("my notes")
s = spot("Shopping 2")
ui.check("notes: on a card in the app", s is not None, s)
ui.capture(f"{MODE}-card-notes")

# "+"
ui.pointer("keydown", CTRL, "key", 49, "keyup", CTRL)
time.sleep(0.6)
plus = spot("Attach", role=None)
ui.check("the + button has a name", plus is not None, [s[:2] for s in spots()][:40])
if plus:
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('jarvis')) { const g = w.frameGeometry; w.frameGeometry = {x: 60, y: 60, width: g.width, height: g.height} }")
    time.sleep(1)
    stood = ui.window("jarvis")
    plus = spot("Attach")
    ui.click(*plus[4], 1)
    ui.capture(f"{MODE}-plus-menu")
    ui.key(108)         # Down, Down, Return: Take Screenshot
    ui.key(108)
    ui.key(ui.RETURN, 2.5)
    away = lambda: "true" in ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('jarvis')) print(w.minimized)")  # noqa: E731
    ui.check("the window steps aside for the picture", away())
    ui.pointer("move", 200, 200, "wait", 100, "down", "wait", 60, "move", 400, 300, "wait", 60, "move", 500, 380, "wait", 60, "up")
    ui.wait_for(lambda: not away(), 10)
    time.sleep(1.5)
    back = ui.window("jarvis")
    ui.check("it comes back with the picture attached", not away() and any(s[0].startswith("Screenshot") for s in spots()), [s[0] for s in spots()][-12:])
    ui.check("where it stood", list(back or []) == list(stood), (back, stood))
    ui.capture(f"{MODE}-plus-screenshot")
    plus = spot("Attach")
    ui.click(*plus[4], 1)
    ui.key(108)
    ui.key(108)
    ui.key(ui.RETURN, 2)
    ui.key(1, 1.5)      # Escape in the selector
    ui.check("given up: the window comes back as it was", ui.wait_for(lambda: not away(), 8) and "jarvis" in ui.active_window() and sum(s[0].startswith("Screenshot") for s in spots()) == 1)
    ui.click(*spot("Attach")[4], 1)
    ui.key(108)
    ui.key(ui.RETURN, 3)
    chooser = ui.window("Attach to Your Question", 8)
    ui.check("Attach File… opens the file panel", chooser is not None)
    time.sleep(1)
    ui.capture(f"{MODE}-plus-file")
    if chooser:
        ui.click(chooser[0] + 230, chooser[1] + 110)      # the only file there
        ui.click(chooser[0] + chooser[2] - 60, chooser[1] + chooser[3] - 32, 2.5)
        ui.check("the chosen file joins the picture", any(s[0] == "lab.txt" for s in spots()) and any(s[0].startswith("Screenshot") for s in spots()), [s[0] for s in spots()][-12:])
        ui.capture(f"{MODE}-plus-chosen")
os.killpg(portal.pid, 15)

# what close_window does once the user has pressed Allow
ident = next((w["id"] for w in windows() if "textedit" in w["app"]), "")
ui.check("close: the window goes", "true" in glass("CloseWindow", ident) and ui.wait_for(lambda: not any(w["id"] == ident for w in windows()), 5), windows())
ui.check("close: an unknown one is refused", "false" in glass("CloseWindow", "nope"))
for p in (app, edit, term):
    p.terminate()
log = Path(f"{ui.OUT}/jarvis.log").read_text()
ui.check("no QML errors", not any(w in log for w in ("TypeError", "ReferenceError", "Unable to assign", "is not a type")), log[-600:])
ui.finish()
