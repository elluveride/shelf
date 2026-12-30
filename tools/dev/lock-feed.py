#!/usr/bin/env python3
"""Now Playing and notifications in the real greeter (kscreenlocker_greet --testing) inside the nested KWin. The lock state is
a fake org.freedesktop.ScreenSaver on the private bus. Never sends the greeter a password or a click outside the player:
PAM would count a failed attempt against the real account.
  LOCK_DATA=DESTDIR/usr/share  SHOT_APP_CMD='python3 tools/dev/lock-feed.py dark' ... dark-run-lockfeed   (see tile-menu.py)
LOCK_BREAK=1: LockFeed.qml with a syntax error (in a copy of LOCK_DATA's theme); the password screen has to come up all
the same: look at the capture."""
import os
import re
import shutil
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
# Now Playing at 1440x900: 344 x 94, its bottom 263 above the screen's
ROW, BAR = 900 - 263 - 94 + 34, 900 - 263 - 17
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


ART = [os.environ["XDG_RUNTIME_DIR"] + f"/art{i}.png" for i in (0, 1)]
for path, colour in zip(ART, ("#c0392b", "#2980b9")):
    im = Image.new("RGB", (512, 512), colour)
    ImageDraw.Draw(im).ellipse((96, 96, 416, 416), fill="#f1c40f")
    im.save(path)
procs = [subprocess.Popen(["python3", "-c", FAKE]),
         subprocess.Popen(["python3", f"{ui.HERE}/../../shell/tests/fake-mpris.py", "--name", "firefox.instance_1_12", "--identity", "Mozilla zen",
                           "--profile", "/x/shelf-music", "--zen-trackid", "--art", ART[0], "--art", ART[1],
                           "--track", "Midnight City|M83|Hurry Up", "--track", "Wait|M83|Hurry Up"], stdin=subprocess.PIPE)]
time.sleep(2.5)
ui.hold_pointer()
procs[0].send_signal(signal.SIGUSR1)
time.sleep(0.8)
ui.check("the shell writes the feed when the screen locks", os.path.exists(RUN + "/feed.ini"))
notify("Messages", "org.shelf.textedit", "Coach Becker", "Tempo run moved to 6:15 AM tomorrow.")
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
    notify("Calendar", "org.shelf.calculator", "Reading list", "Due Thursday 1900")
    time.sleep(2)
    ui.capture(f"lock-{MODE}-2")
    # the player's own button (1440x900): the click must stay on it, or the greeter starts PAM
    def playing():
        return '\\"playing\\":true' in open(RUN + "/feed.ini").read()
    def feed():
        return open(RUN + "/feed.ini").read()
    before = playing()
    ui.click(830, ROW, 2.5)
    ui.check("play/pause works from the lock screen", playing() != before, (before, playing()))
    ui.click(830, ROW, 2.5)
    ui.click(864, ROW, 2.5)
    ui.check("next works from the lock screen", "Wait" in feed(), feed())
    ui.capture(f"lock-{MODE}-3-next")
    ui.click(720, BAR, 2.5)
    pos = float(re.search(r'\\"position\\":([0-9.]+)', feed()).group(1))
    ui.check("seeking from the lock screen", 80 < pos < 120, pos)
    ui.capture(f"lock-{MODE}-4-sought")
    ui.click(796, ROW, 2.5)
    ui.check("previous works from the lock screen", "Midnight" in feed())
    procs[0].send_signal(signal.SIGUSR2)
    time.sleep(0.6)
    ui.check("nothing is left after unlocking", not os.path.isdir(RUN) or not os.listdir(RUN))
for p in procs:
    p.kill()
ui.finish()
