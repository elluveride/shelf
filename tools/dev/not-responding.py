#!/usr/bin/env python3
"""Shelf's alert for a hung app, started by KWin itself. KWin looks for kwin_killer_helper next to its own binary, so the
nested one has to be a COPY of kwin_wayland with apps/not-responding/kwin_killer_helper beside it, first in PATH, with
SHELF_SESSION=1 and SHELF_NOT_RESPONDING=build/bin/shelf-not-responding exported.
  SHOT_APP_CMD='python3 tools/dev/not-responding.py dark' ... dark-run-hung   (see tile-menu.py)"""
import os
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
CLOSE = 'for (const w of workspace.windowList()) if (w.caption.includes("Hung App")) w.closeWindow()'


def alert(wait):
    return ui.window("notresponding", wait)


def hang():
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", "org.shelf.textedit", "--title", "Hung App"])
    assert ui.window("Hung App")
    time.sleep(1)
    p.send_signal(signal.SIGSTOP)
    ui.kwin_js(CLOSE)
    return p


ui.hold_pointer()
app = hang()
ui.check("KWin shows Shelf's alert", alert(25) is not None)
time.sleep(1)
ui.capture(f"hung-{MODE}")
kde = subprocess.run(["pgrep", "-u", str(os.getuid()), "-fa", "^/usr/lib/kwin_killer_helper"], capture_output=True, text=True).stdout
ui.check("and not KDE's", kde == "", kde)
app.send_signal(signal.SIGCONT)
time.sleep(2)
ui.check("the alert goes when the app answers", alert(0) is None)
app.kill()
app.wait()

app = hang()
g = alert(25)
ui.check("the alert is back for the next one", g is not None)
time.sleep(0.8)
ui.key(ui.RETURN, 1.0)
ui.check("Return waits: the alert goes, the app stays", alert(0) is None and app.poll() is None)
app.send_signal(signal.SIGCONT)
time.sleep(1)
app.kill()
app.wait()

app = hang()
g = alert(25)
time.sleep(0.8)
ui.click(g[0] + g[2] * 0.27, g[1] + g[3] * 0.87, 1.5)
ui.check("Force Quit ends the app", app.poll() is not None, app.poll())
ui.check("and the alert", alert(0) is None)
if app.poll() is None:
    app.kill()
ui.finish()
