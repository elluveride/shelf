#!/usr/bin/env python3
"""shelf-overlay takes neither clicks nor keys, and nothing of it stays: not after `off`, a signal or a crash.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 SHOT_APP_CMD="python3 tools/dev/overlay-check.py" tools/dev/kwin-shot.sh build OUT dark-run-overlay"""
import os
import signal
import subprocess
import sys
import time

import dbus

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

OVERLAY = f"{ui.BUILD}/bin/shelf-overlay"
scripting = dbus.Interface(dbus.SessionBus().get_object("org.kde.KWin", "/Scripting", introspect=False), "org.kde.kwin.Scripting")
ui.hold_pointer()


def count(pid):
    return int(ui.kwin_js(f"print(workspace.windowList().filter(w => w.pid == {pid}).length)"))


def title():
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('TYPED:')) print(w.caption)")


page = os.path.join(os.environ["HOME"], "typed.qml")
with open(page, "w") as f:
    f.write('import QtQuick\nWindow { id: w; visible: true; property int n: 0; width: 500; height: 300; title: "TYPED:" + t.text + "/" + n\n'
            '    TextEdit { id: t; anchors.fill: parent; focus: true }\n    MouseArea { anchors.fill: parent; onPressed: ++w.n } }\n')
app = subprocess.Popen(["/usr/lib/qt6/bin/qml", page])
x, y, _w, _h = ui.window("TYPED", 20)
for how in (signal.SIGKILL, signal.SIGTERM, None):
    o = subprocess.Popen([OVERLAY, "--panel", "on"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(4)
    script = f"shelf-overlay-{o.pid}"
    ui.check("it is up", count(o.pid) == 2 and bool(scripting.isScriptLoaded(script)))
    before = title()
    ui.click(int(x + 100), int(y + 100))
    ui.key(30, 1)
    now = title()
    ui.check("clicks and keys go through", now.split("/")[1] != before.split("/")[1] and len(now) > len(before), now)
    if how:
        o.send_signal(how)
    else:
        subprocess.run([OVERLAY, "off"], stdout=subprocess.DEVNULL)
    o.wait(10)
    time.sleep(1.5)
    ui.check(f"after {how.name if how else 'off'}: no window, no script in KWin", count(o.pid) == 0 and not scripting.isScriptLoaded(script))
app.kill()
ui.finish()
sys.exit(bool(ui.failures))
