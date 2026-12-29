#!/usr/bin/env python3
"""Jarvis' local calendar in the Calendar widget (desktop and Notification Center) and in the Jarvis app, on the real KWin and shell of a nested session, with the
real daemon behind the mock Messages API. Needs no GPU: run it in `bwrap --dev-bind / / --tmpfs /dev/dri --die-with-parent`.
  tools/dev/calendar-e2e.sh light|dark"""
import json
import os
import subprocess
import sys
import time
from datetime import date, datetime, timedelta
from pathlib import Path

HERE = Path(__file__).resolve().parent
MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ.update(PATH=f"{PREFIX}/bin:" + os.environ["PATH"], QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE")
DATA = Path(os.environ["XDG_DATA_HOME"]) / "shelf/agent"
UPCOMING = DATA / "calendar/upcoming.json"


def day(n):
    return (date.today() + timedelta(days=n)).isoformat()


def agent(method, *args):
    r = subprocess.run(["busctl", "--user", "--json=short", "--auto-start=no", "call", "org.shelf.Agent1", "/org/shelf/Agent1", "org.shelf.Agent1", method, *map(str, args)],
                       capture_output=True, text=True)
    return json.loads(r.stdout)["data"][0] if r.returncode == 0 and r.stdout.strip() else None


def on_bus(name):
    return "true" in subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.DBus", "--object-path", "/org/freedesktop/DBus",
                                     "--method", "org.freedesktop.DBus.NameHasOwner", name], capture_output=True, text=True).stdout


def rows(app="shelf-shell"):
    """[(name, description, role, centre in its window)] of what is on screen"""
    out = []
    for node, r, n, _, b in a11y.walk(a11y.app(app, 5)):
        if b[2] > 0 and n:
            out.append((n, node.get_description() or "", r, (b[0] + b[2] / 2, b[1] + b[3] / 2)))
    return out


def row(name, app="shelf-shell", wait=6, pick=lambda r: True):
    end = time.time() + wait
    while True:
        hit = next((r for r in rows(app) if name in r[0] and pick(r)), None)
        if hit or time.time() > end:
            return hit
        time.sleep(0.2)


def gone(name, app="shelf-shell", wait=6):
    return ui.wait_for(lambda: row(name, app, 0) is None, wait)


def ask(text):
    """through the daemon, as Spotlight does (the mock's keywords pick the tool)"""
    return agent("Ask", "ss", "", text)


def in_app(name, **kw):
    g = ui.window("jarvis", 5)
    r = row(name, "shelf-jarvis", **kw)
    return r and (r[0], r[1], r[2], (g[0] + r[3][0], g[1] + r[3][1]))


ui.hold_pointer()
time.sleep(1)

# ---- the widget
ui.check("nothing planned: the medium widget says so", row("No upcoming events") is not None)
ui.capture(f"{MODE}-empty")
t = time.time()
ask("practice please")
r = row("Track practice", wait=8)
ui.check("an event shows without a click", r is not None and "Tomorrow, 3:00 – 4:00 PM, North field" == r[1], (r, round(time.time() - t, 1)))
subprocess.run([sys.executable, "-c", f"""
import sys; sys.path.insert(0, {str(HERE.parents[1] / 'agent')!r})
from pathlib import Path
from shelf_agent.events import Calendar, EventStore, parse_span
s = EventStore(Path({str(DATA)!r}) / 'calendar.sqlite3'); c = Calendar(s)
s.add('Physics lab with a title that is much too long for a small widget', 'Room 214', parse_span({day(0)!r} + 'T23:15', {day(0)!r} + 'T23:45'))
s.add('Spirit week', '', parse_span({day(0)!r}, {day(2)!r}))
s.add('<b>Markup</b> <img src="file:///etc/passwd">', '', parse_span({day(1)!r} + 'T09:00', ''))
"""], check=True)
ui.check("several, the day's first", row("Spirit week") is not None and row("Physics lab") is not None)
ui.check("their text is never markup", row("<b>Markup</b>") is not None)
ui.kwin_js("for (const w of workspace.windowList()) if (w.normalWindow && w.minimizable) w.minimized = true")
time.sleep(1)
ui.capture(f"{MODE}-desktop")
ui.shell("ToggleNotificationCenter")
time.sleep(1.5)
ui.capture(f"{MODE}-notification-center")
right = lambda r: r[3][0] > 1080  # noqa: E731
r = row("Spirit week", pick=right)
ui.check("Notification Center's calendar lists them", r is not None, r)

# ---- a click opens the event in Jarvis
if r:
    ui.click(r[3][0], r[3][1] + 28, 1)      # its surface starts under the menu bar
    ui.check("a click opens Jarvis", ui.window("jarvis", 15) is not None)
    s = in_app("Done", wait=10)
    ui.check("with the event", s is not None and in_app("Spirit week") is not None)
    ui.check("in front", "jarvis" in ui.active_window(), ui.active_window())
    ui.check("Notification Center went", row("Spirit week", wait=0, pick=right) is None)
    time.sleep(0.6)
    ui.capture(f"{MODE}-event-sheet")
    ui.click(*s[3], 1)
    ui.check("Done puts the sheet away", in_app("Done", wait=0) is None)
    # with Jarvis open and in the Dock: the same window comes back
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('jarvis')) w.minimized = true")
    time.sleep(1.2)
    r = row("Physics lab", pick=lambda r: r[3][0] < 1080)
    ui.click(*r[3], 2.5)
    ui.check("from the desktop, Jarvis in the Dock: its window comes back", "jarvis" in ui.active_window(), ui.active_window())
    ui.check("with the other event", in_app("Physics lab") is not None)
    time.sleep(0.8)      # the sheet has come down
    ui.click(*in_app("Delete\u2026", pick=lambda r: r[0].startswith("Delete"))[3], 0.8)
    ui.check("Delete asks first", in_app("can't be undone") is not None and "Physics" in UPCOMING.read_text())
    ui.capture(f"{MODE}-event-delete")
    ui.key(ui.ESC, 0.6)
    ui.key(ui.ESC, 0.8)
    ui.check("Escape keeps it", in_app("Delete\u2026", wait=0) is None and "Physics" in UPCOMING.read_text())
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('jarvis')) w.minimized = true")
    time.sleep(1.2)
    ui.click(*row("Physics lab", pick=lambda r: r[3][0] < 1080)[3], 2.5)
    time.sleep(0.8)      # the sheet has come down
    ui.click(*in_app("Delete\u2026", pick=lambda r: r[0].startswith("Delete"))[3], 0.8)
    ui.click(*in_app("Delete", pick=lambda r: r[0] == "Delete")[3], 0.8)
    ui.check("Delete takes it out of the widget at once", gone("Physics lab", wait=2))
    ui.quit_apps("shelf-jarvis")
    time.sleep(1)

# ---- without the daemon: what is there stays, a change of the file shows, and nobody starts it
for d in filter(str.isdigit, os.listdir("/proc")):
    try:
        if b"shelf-agent" in open(f"/proc/{d}/cmdline", "rb").read() and os.environ["XDG_RUNTIME_DIR"].encode() in open(f"/proc/{d}/environ", "rb").read():
            os.kill(int(d), 15)
    except OSError:
        pass
ui.check("(the daemon is gone)", ui.wait_for(lambda: not on_bus("org.shelf.Agent1"), 5))
ui.check("without it the events stay", row("Spirit week") is not None)
data = json.loads(UPCOMING.read_text())
data["events"].append(dict(data["events"][0], key="99", title="Written by hand", place="", start=None, end=None, day=day(0), last_day=day(0)))
tmp = UPCOMING.with_suffix(".tmp")
tmp.write_text(json.dumps(data))
t = time.time()
tmp.replace(UPCOMING)
ui.check("a new file shows at once", row("Written by hand", wait=3) is not None, f"{time.time() - t:.1f} s with the screen reader")
ui.check("the shell never started the daemon", not on_bus("org.shelf.Agent1"))
ui.finish()
