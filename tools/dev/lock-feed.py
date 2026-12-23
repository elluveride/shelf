#!/usr/bin/env python3
"""Now Playing and notifications in the real greeter (kscreenlocker_greet --testing) inside the nested KWin. The lock state is
a fake org.freedesktop.ScreenSaver on the private bus. Never sends the greeter a password or a click outside the player:
PAM would count a failed attempt against the real account.
  LOCK_DATA=DESTDIR/usr/share  SHOT_APP_CMD='python3 tools/dev/lock-feed.py dark' ... dark-run-lockfeed   (see tile-menu.py)
LOCK_BREAK=1: LockFeed.qml with a syntax error (in a copy of LOCK_DATA's theme); the password screen has to come up all
the same: look at the capture."""
import os
import shutil
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
BROKEN = os.environ.get("LOCK_BREAK") == "1"
RUN = os.environ["XDG_RUNTIME_DIR"] + "/shelf-lock"
FAKE = """
import dbus, dbus.service, dbus.mainloop.glib, signal
from gi.repository import GLib
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
class S(dbus.service.Object):
    on = False
    @dbus.service.method("org.freedesktop.ScreenSaver", out_signature="b")
    def GetActive(self): return self.on
    @dbus.service.signal("org.freedesktop.ScreenSaver", signature="b")
    def ActiveChanged(self, on): pass
name = dbus.service.BusName("org.freedesktop.ScreenSaver", bus, replace_existing=True, allow_replacement=True, do_not_queue=False)
objs = [S(bus, p) for p in ("/ScreenSaver", "/org/freedesktop/ScreenSaver")]
def flip(on):
    for o in objs: o.on = on; o.ActiveChanged(on)
    return True
GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGUSR1, flip, True)
GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGUSR2, flip, False)
GLib.MainLoop().run()
"""


def notify(app, icon, title, body):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path",
                    "/org/freedesktop/Notifications", "--method", "org.freedesktop.Notifications.Notify", app, "0", icon, title,
                    body, "[]", "{}", "0"], check=True, stdout=subprocess.DEVNULL)


procs = [subprocess.Popen(["python3", "-c", FAKE]),
         subprocess.Popen(["python3", f"{ui.HERE}/../../shell/tests/fake-mpris.py", "--name", "lock", "--track", "Midnight City|M83|Hurry Up",
                           "--track", "Wait|M83|Hurry Up"])]
time.sleep(2.5)
ui.hold_pointer()
procs[0].send_signal(signal.SIGUSR1)
time.sleep(0.8)
ui.check("the shell writes the feed when the screen locks", os.path.exists(RUN + "/feed.ini"))
notify("Messages", "org.shelf.textedit", "Coach Brecht", "Tempo run moved to 6:15 AM tomorrow.")
data = os.environ["LOCK_DATA"]
if BROKEN:
    shutil.copytree(data + "/plasma/shells", ui.OUT + "/broken/plasma/shells", dirs_exist_ok=True)
    data = ui.OUT + "/broken"
    with open(data + "/plasma/shells/org.shelf.lockscreen/contents/lockscreen/LockFeed.qml", "w") as f:
        f.write("Item { {{{")
env = dict(os.environ, XDG_DATA_DIRS=data + ":" + os.environ.get("XDG_DATA_DIRS", "/usr/share"),
           QT_QUICK_BACKEND="software", QT_FORCE_STDERR_LOGGING="1")
log = open(f"{ui.OUT}/greeter-{MODE}{'-broken' if BROKEN else ''}.log", "w")
greeter = subprocess.Popen(["/usr/lib/kscreenlocker_greet", "--testing", "--shell", "org.shelf.lockscreen"], env=env, stdout=log, stderr=log)
procs.append(greeter)
time.sleep(5)
ui.check("the greeter runs", greeter.poll() is None)
ui.capture(f"lock-{MODE}-{'broken-feed' if BROKEN else '1'}")
if not BROKEN:
    notify("Calendar", "org.shelf.calculator", "Test roster", "Due Thursday 1900")
    time.sleep(2)
    ui.capture(f"lock-{MODE}-2")
    # the player's own button (1440x900): the click must stay on it, or the greeter starts PAM
    def playing():
        return '\\"playing\\":true' in open(RUN + "/feed.ini").read()
    before = playing()
    ui.click(830, 602, 2.5)
    ui.check("play/pause works from the lock screen", playing() != before, (before, playing()))
    procs[0].send_signal(signal.SIGUSR2)
    time.sleep(0.6)
    ui.check("nothing is left after unlocking", not os.path.isdir(RUN) or not os.listdir(RUN))
for p in procs:
    p.kill()
ui.finish()
