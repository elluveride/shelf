#!/usr/bin/env python3
"""Force Quit when Xwayland itself is stuck, as after a graphics error (Steam, 26 December): the app's process goes, its window
stayed. In a nested session with an Xwayland of its own, which is stopped here (SIGSTOP) to be stuck:
  SHOT_KWIN_ARGS=--xwayland SHOT_APP_CMD='python3 tools/dev/xwayland-stuck.py' ... dark-run-stuck   (KWin copy as in not-responding.py)"""
import os
import signal
import socket
import struct
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402


UP, ALT, SHELF = 103, 56, "org.shelf.textedit"
CLOSE = 'for (const w of workspace.windowList()) if (w.caption.includes("%s")) w.closeWindow()'


def xwayland(but=0, wait=0):
    """(pid, display, password file) of the nested KWin's own, never another session's"""
    mine = b"XDG_RUNTIME_DIR=" + os.environ["XDG_RUNTIME_DIR"].encode()
    end = time.time() + wait
    while True:
        for d in filter(str.isdigit, os.listdir("/proc")):
            try:
                if open(f"/proc/{d}/comm").read() != "Xwayland\n" or mine not in open(f"/proc/{d}/environ", "rb").read().split(b"\0"):
                    continue
                a = open(f"/proc/{d}/cmdline").read().split("\0")
            except OSError:
                continue   # gone, or not ours to read
            if int(d) != but:
                return int(d), a[1], a[a.index("-auth") + 1] if "-auth" in a else ""
        if time.time() > end:
            return 0, "", ""
        time.sleep(0.3)


def wake():
    """KWin starts Xwayland for the first app that asks: ask at the socket that is this KWin's"""
    mine = b"XDG_RUNTIME_DIR=" + os.environ["XDG_RUNTIME_DIR"].encode()
    for f in os.listdir("/tmp/.X11-unix"):
        s = socket.socket(socket.AF_UNIX)
        s.settimeout(2)   # others may be stuck
        try:
            s.connect("/tmp/.X11-unix/" + f)
            pid = struct.unpack("3i", s.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))[0]
            if mine in open(f"/proc/{pid}/environ", "rb").read().split(b"\0"):
                s.settimeout(10)
                s.send(b"l\0\x0b\0" + bytes(8))
                s.recv(8)
                return
        except OSError:
            pass   # another user's or an old one
        finally:
            s.close()


def xapp(title, x):
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", SHELF, "--title", title],
                         env=dict(os.environ, QT_QPA_PLATFORM="xcb", DISPLAY=x[1], **({"XAUTHORITY": x[2]} if x[2] else {})))
    ui.check(f"{title}: its window is there", ui.window(title) is not None)
    time.sleep(1)
    return p


def gone(title, secs):
    end = time.time() + secs
    while ui.window(title, 0) is not None:
        if time.time() > end:
            return False
        time.sleep(0.5)
    return True


def dock_force_quit():
    """the Dock menu's last item with Option held"""
    app = ui.kwin_js('for (const w of workspace.windowList()) if (w.caption.includes("X11 app")) print(w.desktopFileName || w.resourceClass)')
    ui.shell("DockMenu", app.splitlines()[-1])
    time.sleep(1)
    ui.key(UP)
    ui.pointer("keydown", ALT, "wait", 200, "key", ui.RETURN, "wait", 300, "keyup", ALT)


os.makedirs(ui.OUT, exist_ok=True)
ui.hold_pointer()
wake()
x = xwayland(wait=10)
ui.check("the nested session has an Xwayland", x[0] > 0, x[1])

# healthy: force quit takes the app and leaves Xwayland alone
app = xapp("X11 app one", x)
dock_force_quit()
ui.check("Force Quit ends the app and its window", gone("X11 app one", 5) and app.wait(5) == -9)
time.sleep(12)
ui.check("a healthy Xwayland is left alone", xwayland()[0] == x[0])

# stuck: the window outlives the app until Xwayland is replaced
app = xapp("X11 app two", x)
os.kill(x[0], signal.SIGSTOP)
dock_force_quit()
ui.check("the app is gone", app.wait(5) == -9)
time.sleep(1)
ui.check("its window isn't, as with Steam", ui.window("X11 app two", 0) is not None)
ui.check("then the window goes too", gone("X11 app two", 20))
wake()
y = xwayland(but=x[0], wait=10)
ui.check("there is a new Xwayland", y[0] > 0)

# the alert for a hung app, which was an X11 window itself
app = xapp("X11 app three", y)
os.kill(y[0], signal.SIGSTOP)
ui.kwin_js(CLOSE % "X11 app three")
g = ui.window("notresponding", 30)
ui.check("the alert shows although Xwayland is stuck", g is not None)
time.sleep(1)
ui.capture("stuck-alert")
if g:
    ui.click(g[0] + g[2] * 0.27, g[1] + g[3] * 0.87, 1.5)
    ui.check("its Force Quit ends the app", app.wait(5) == -9)
    ui.check("and its window", gone("X11 app three", 20))
wake()
z = xwayland(but=y[0], wait=10)
app = xapp("X11 app four", z)   # and X11 apps work again
app.kill()
app.wait()
ui.check("everything is tidy", gone("X11 app four", 5))
ui.finish()
