#!/usr/bin/env python3
"""Apps that stop answering: the wait cursor over their windows, "(Not Responding)" in Force Quit, live. HUNG_X11=1: X11 apps
(SHOT_KWIN_ARGS=--xwayland).
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<shots>
  SHOT_APP_CMD='python3 tools/dev/hung-apps.py dark' SHOT_APP_WAIT=150 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-hung"""
import os
import signal
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE, X11 = sys.argv[1] if len(sys.argv) > 1 else "dark", os.environ.get("HUNG_X11") == "1"
NAME = f"hung{'-x11' if X11 else ''}-{MODE}"
UNDER = 'print([...workspace.windowList()].filter(w => w.caption.includes("%s")).map(w => w.internalId.toString()).join())'


def app(title, app_id, x):
    env = dict(os.environ)
    if X11:
        env.update(QT_QPA_PLATFORM="xcb", DISPLAY=XW[1], **({"XAUTHORITY": XW[2]} if XW[2] else {}))
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", app_id, "--title", title], env=env)
    assert ui.window(title), title
    ui.kwin_js(f"for (const w of workspace.windowList()) if (w.caption.includes('{title}')) w.frameGeometry = {{x: {x}, y: 200, width: 420, height: 320}}")
    time.sleep(0.8)
    return p


def picture(name):
    return np.asarray(Image.open(ui.capture(name, cursor=True)).convert("RGB")).astype(int)


def hues(img, x, y):
    """how many different strong colours lie around the pointer: the wait cursor has a rainbow of them"""
    part = img[y - 20:y + 30, x - 20:x + 30].reshape(-1, 3)
    part = part[part.max(1) - part.min(1) > 90]
    return len({tuple(v) for v in (part > part.mean(1, keepdims=True)).tolist()}) if len(part) > 40 else 0


def red(img):
    """pixels of the red "(Not Responding)" in the middle of the screen"""
    p = img[150:750, 400:1040]
    return int(((p[..., 0] > 200) & (p[..., 1] < 110) & (p[..., 2] < 110)).sum())


def stir(x, y, secs):
    ui.pointer(*sum((["move", x + i % 2 * 4, y, "wait", 100] for i in range(int(secs * 10))), []))


ui.hold_pointer()
if X11:
    ui.wake_xwayland()
    XW = ui.xwayland(wait=10)
one, two = app("Alpha", "org.shelf.textedit", 120), app("Beta", "org.shelf.calculator", 800)
ids = {t: ui.kwin_js(UNDER % t) for t in ("Alpha", "Beta")}
stir(300, 400, 4)
ui.check("nothing hangs", ui.glass("HungWindows") == [] and hues(picture(NAME + "-before"), 300, 400) == 0)

one.send_signal(signal.SIGSTOP)
stir(300, 400, 4)
ui.check("the app under the pointer is noticed", ui.glass("HungWindows") == [ids["Alpha"]], ui.glass("HungWindows"))
a = picture(NAME + "-cursor")
ui.check("the wait cursor turns over it", hues(a, 300, 400) >= 3, hues(a, 300, 400))
time.sleep(0.2)
ui.check("and it does turn", (picture(NAME + "-cursor-2")[380:430, 280:330] != a[380:430, 280:330]).any())
stir(300, 215, 0.5)
ui.check("also over its title", hues(picture(NAME + "-title"), 300, 215) >= 3)
stir(1000, 400, 0.5)
ui.check("not over another app", hues(picture(NAME + "-other"), 1000, 400) == 0)
ui.click(1000, 400)
ui.check("which can still be clicked", "Beta" in ui.active_window(), ui.active_window())
stir(600, 700, 0.5)
ui.check("nor over the desktop", hues(picture(NAME + "-desktop"), 600, 700) == 0)

ui.pointer("keydown", 125, "keydown", 56, "key", 1, "keyup", 56, "keyup", 125)
time.sleep(1.5)
listed = red(picture(NAME + "-list"))
ui.check("Force Quit says so in red", listed > 40, listed)
one.send_signal(signal.SIGCONT)
ui.check("an app that answers again is noticed", ui.wait_for(lambda: ui.glass("HungWindows") == [], 4))
time.sleep(0.4)
ui.check("and the open list follows", red(picture(NAME + "-list-answers")) == 0)
one.send_signal(signal.SIGSTOP)      # nobody touches anything now
ui.check("one that hangs while the list is open, too", ui.wait_for(lambda: ui.glass("HungWindows") == [ids["Alpha"]], 6))
time.sleep(0.4)
ui.check("in red again", red(picture(NAME + "-list-again")) > 40)

ui.key(ui.DOWN)                      # Beta is in front, Alpha the second
ui.capture(NAME + "-list-selected")
ui.key(ui.RETURN, 0.8)
ui.capture(NAME + "-question")
ui.check("Return asks and doesn't quit", one.poll() is None)
ui.key(ui.RETURN, 0.5)
ui.check("nor does a second one", one.poll() is None)
two.kill()
two.wait()
time.sleep(1)
ui.capture(NAME + "-list-live")
one.kill()
one.wait()
ui.check("nothing is left over", ui.wait_for(lambda: ui.glass("HungWindows") == [], 3))
time.sleep(0.5)
ui.capture(NAME + "-list-empty")
ui.key(ui.ESC)
ui.finish()
