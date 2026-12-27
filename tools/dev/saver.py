#!/usr/bin/env python3
"""Runs inside tools/dev/saver.sh: the wallpaper screen saver in real locks of the nested KWin, with the real greeter and a
password that is only this sandbox's ("test"). Cases (default: all but the last three):
  idle     starts by itself on every display, moves, and a key or the pointer ends it without a password while none is due
  due      still running when the password is due; then a key and the pointer lead to the lock screen, on every display
  now      "Require password: immediately": the desktop is never shown again, the saver starts all the same
  never    no password at all
  inhibit  an app that keeps the screen awake (both ways KDE knows)
  crash    the greeter dies: before and after the password is due, and with a saver that doesn't load
  hang     the saver's own way out is broken: the lock screen takes it away
  displays one goes and comes back while it runs; main display only
  pictures light, dark and by the time of day, whatever the desktop shows
  hand     hot corner and org.shelf.Shell Session("screensaver"), with the switch off
  off      switched off: the lock screen as before
  typing[:N]  N (20) plain locks, no saver, opened by the password: how reliable the harness itself is
  cost     redraws, CPU time and memory while it runs and not running (displays off: saver-dpms.sh)
  run[:N]  N (200) starts and stops: memory of KWin and the shell.  plain[:N]: the same without the saver, to compare"""
import json
import os
import shutil
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import dbus  # noqa: E402
from PIL import Image, ImageChops, ImageStat  # noqa: E402

MODE = sys.argv[1]
CASES = sys.argv[2:] or ["idle", "due", "now", "never", "inhibit", "crash", "hang", "displays", "pictures", "hand", "off"]
RUNTIME, CONFIG = os.environ["XDG_RUNTIME_DIR"], os.environ["XDG_CONFIG_HOME"]
SHOT = os.path.dirname(RUNTIME.rstrip("/"))
THEME = f"{SHOT}/prefix/share/plasma/shells/org.shelf.lockscreen/contents/lockscreen"
W, H = int(os.environ.get("SHOT_W", 1440)), int(os.environ.get("SHOT_H", 900))
# never the real session, never the real PAM
assert "/run/dbus/" not in os.environ["DBUS_SYSTEM_BUS_ADDRESS"] and "/run/user/" not in RUNTIME
assert "expose_authtok" in open("/etc/pam.d/kde").read() and sorted(os.listdir("/etc/pam.d")) == sorted(os.listdir("/usr/lib/pam.d"))
bus = dbus.SessionBus()


def saver(method, *args, iface="org.freedesktop.ScreenSaver", keep=False):
    return dbus.Interface(bus.get_object("org.freedesktop.ScreenSaver", "/ScreenSaver", introspect=False), iface).get_dbus_method(method)(*args)


def locked():
    return bool(saver("GetActive"))


def until(what, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(0.05)
    return bool(what())


def stat(pid):
    s = open(f"/proc/{pid}/stat").read()
    return [s[s.index("(") + 1:s.rindex(")")]] + s[s.rindex(")") + 2:].split()


def processes():
    out = {}
    for d in os.listdir("/proc"):
        if d.isdigit():
            try:
                f = stat(d)
                out[int(d)] = (f[0], int(f[2]), f[1])
            except OSError:
                pass
    return out


def nested_kwin():
    """Only a KWin started by the harness script this runs in: its parent is one of ours, and names our output folder."""
    ps, mine, p = processes(), set(), os.getpid()
    while p > 1:
        if SHOT in open(f"/proc/{p}/cmdline").read():
            mine.add(p)
        p = ps[p][1]
    found = [pid for pid, (name, parent, _) in ps.items() if name == "kwin_wayland" and parent in mine]
    assert len(found) == 1, found
    return found[0]


KWIN = nested_kwin()
SHELL = next(p for p, (n, parent, _) in processes().items() if n == "shelf-shell" and parent == processes()[KWIN][1])


def greeter():
    g = [p for p, (n, parent, state) in processes().items() if n.startswith("kscreenlocker") and parent == KWIN and state != "Z"]
    return g[0] if g else None


def arguments(pid):
    return open(f"/proc/{pid}/cmdline").read().split("\0")


def conf(file, group, **values):
    for k, v in values.items():
        subprocess.run(["kwriteconfig6", "--file", file, "--group", group, "--key", k, str(v)], check=True)


def timing(idle=2.0, grace=60, password=True, auto=True):
    """idle and grace in seconds; kscreenlocker's own settings, as System Settings writes them"""
    conf("kscreenlockerrc", "Daemon", Timeout=idle / 60, LockGrace=grace, RequirePassword=str(password).lower(), Autolock=str(auto).lower())
    saver("configure", iface="org.kde.screensaver")


def shell_conf(**values):
    conf(f"{CONFIG}/shelf/shell.conf", "ScreenSaver", **values)


def shot(name):
    return Image.open(ui.capture(f"saver-{MODE}-{name}")).convert("RGB")


def differ(a, b, box=None):
    a, b = (a.crop(box), b.crop(box)) if box else (a, b)
    d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 12 else 0)
    return ImageStat.Stat(d).sum[0] / 255 / (d.width * d.height)


def displays(im):
    return [(x, 0, x + W, H) for x in range(0, im.width - W + 1, W)]


def account(box):   # the avatar: only the lock screen has it (it moves up when the field is shown, so look at both places)
    return (box[0] + W // 2 - 16, H - 158, box[0] + W // 2 + 16, H - 126)


def shows_lock(im, box):
    x, y, x2, y2 = account(box)
    avatar = LOCK.crop((x, y, x2, y2))
    return any(ImageStat.Stat(ImageChops.difference(im.crop((x, y - up, x2, y2 - up)), avatar).convert("L")).mean[0] < 6 for up in (0, 37, 38))


def shows_saver(im, box):
    return not shows_lock(im, box) and not dark(im, box)


def dark(im, box):
    return ImageStat.Stat(im.crop(box).convert("L")).mean[0] < 3


def wake(x=None):
    ui.pointer("move", x or 300, 300, "wait", 30, "move", (x or 300) + 40, 330)


def password(text="test"):
    ui.key(42, 0.5)   # Shift: the lock screen's first key only wakes it up and is not typed
    ui.type_text(text)
    ui.key(ui.RETURN, 0.1)


def unlock():
    """out of whatever state a case left behind"""
    timing(auto=False)
    if locked():
        ui.key(42, 0.8)
        if locked():
            password()
    ok = until(lambda: not locked(), 8)
    time.sleep(1)
    return ok


def started(name, seconds=8):
    ok = until(locked, seconds)
    ui.check(f"{name}: the real locker runs", ok and until(greeter, 3))
    time.sleep(3.5)   # greeter, fade
    return ok


def running(name, label):
    a = shot(label)
    on = [shows_saver(a, b) for b in displays(a)]
    ui.check(f"{name}: the saver is on every display", all(on), on)
    return a


def case_idle():
    timing(idle=2, grace=60)
    rest = shot("0-desktop")
    until(locked, 8)
    frames = [(time.time(), shot(f"1-fade{i}")) for i in range(8)]
    first = frames[0][1]
    ui.check("idle: the desktop fades out instead of a black screen", not any(dark(f, b) for _, f in frames for b in displays(f)))
    print("     share of changed pixels while it fades:", [round(differ(rest, f), 2) for _, f in frames], first.size)
    time.sleep(2)
    a = running("idle", "2-running")
    time.sleep(10)
    b = shot("3-later")
    ui.check("idle: it moves", all(differ(a, b, box) > 0.01 for box in displays(a)), [round(differ(a, b, box), 3) for box in displays(a)])
    ui.key(57, 0)   # Space
    ui.check("idle: a key ends it, no password", until(lambda: not locked(), 2))
    timing(idle=2, grace=60)
    started("idle, pointer")
    wake()
    ui.check("idle: the pointer ends it, no password", until(lambda: not locked(), 2))


def case_due():
    for how in ("key", "pointer"):
        timing(idle=2, grace=6)
        started("due")
        time.sleep(6)
        running("due", "4-due")
        ui.key(57, 1.2) if how == "key" else (wake(), time.sleep(1.2))
        ui.check(f"due: still locked after the {how}", locked())
        im = shot(f"5-lock-by-{how}")
        ui.check(f"due: the {how} leads to the lock screen on every display", not any(shows_saver(im, b) for b in displays(im)))
        if how == "key":
            password("wrong")
            time.sleep(2.5)
            ui.check("due: a wrong password opens nothing", locked())
        password()   # nothing of the key that ended the saver is in the field
        ui.check(f"due: the password opens it (after the {how})", until(lambda: not locked(), 8))
        time.sleep(1)


def case_now():
    timing(idle=2, grace=0)
    rest = shot("6-now-desktop")
    until(locked, 8)
    im = shot("6-now-first")
    icons = (0, 0, W, 24)   # the menu bar: gone in the first picture after the lock
    ui.check("now: the desktop is not shown after the lock", differ(rest, im, icons) > 0.02, round(differ(rest, im, icons), 3))
    time.sleep(4)
    running("now", "6-now-running")
    wake()
    time.sleep(1.2)
    ui.check("now: locked at once", locked())
    password()
    ui.check("now: the password opens it", until(lambda: not locked(), 8))


def case_never():
    timing(idle=2, grace=5, password=False)
    started("never")
    time.sleep(4)
    running("never", "7-never")
    wake()
    ui.check("never: no password", until(lambda: not locked(), 2))


def case_inhibit():
    held = dbus.bus.BusConnection(os.environ["DBUS_SESSION_BUS_ADDRESS"])   # the cookie lives as long as this connection
    face = dbus.Interface(held.get_object("org.freedesktop.ScreenSaver", "/ScreenSaver", introspect=False), "org.freedesktop.ScreenSaver")
    cookie = face.Inhibit("player", "video")
    timing(idle=2, grace=60)
    time.sleep(6)
    ui.check("inhibit: a playing video keeps it away", not locked())
    face.UnInhibit(cookie)
    ui.check("inhibit: and it comes once that is over", until(locked, 8))
    unlock()
    face.Inhibit("game", "crashes")
    timing(idle=2, grace=60)
    time.sleep(5)
    kept = not locked()
    held.close()   # the player is gone without saying so
    ui.check("inhibit: a player that died doesn't keep it away for ever", kept and until(locked, 8))
    unlock()
    agent = subprocess.Popen([sys.executable, "-c", POWERDEVIL], stdin=subprocess.PIPE)   # PowerDevil's answer for browsers and calls
    time.sleep(1.5)
    timing(idle=2, grace=60)
    time.sleep(6)
    ui.check("inhibit: what PowerDevil knows counts too", not locked())
    agent.send_signal(signal.SIGUSR1)
    ui.check("inhibit: and only while it lasts", until(locked, 10))
    agent.kill()
    agent.wait()


POWERDEVIL = """
import dbus, dbus.service, dbus.mainloop.glib
from gi.repository import GLib
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
N = "org.kde.Solid.PowerManagement.PolicyAgent"
class A(dbus.service.Object):
    @dbus.service.method(N, in_signature="u", out_signature="b")
    def HasInhibition(self, what): return on[0]
    @dbus.service.signal(N, signature="a(ss)as")
    def InhibitionsChanged(self, added, removed): pass
def end(*_):
    on[0] = False
    a.InhibitionsChanged(dbus.Array([], signature="(ss)"), dbus.Array(["player"], signature="s"))
    return True
on = [True]
import signal
GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGUSR1, end)
bus = dbus.SessionBus(); name = dbus.service.BusName(N, bus); a = A(bus, "/org/kde/Solid/PowerManagement/PolicyAgent")
GLib.MainLoop().run()
"""


def case_crash():
    for due in (False, True):
        when = "after" if due else "before"
        timing(idle=2, grace=6 if due else 60)
        started("crash")
        if due:
            time.sleep(6)
        old = greeter()
        os.kill(old, signal.SIGKILL)
        gaps = [locked() for _ in range(40) if not time.sleep(0.05)]
        ui.check(f"crash {when} the password is due: locked all the time", all(gaps))
        until(lambda: greeter() not in (None, old), 5)
        time.sleep(3)
        new = greeter()
        ui.check(f"crash {when}: a new greeter, locking", new not in (None, old) and "--immediateLock" in arguments(new), new and arguments(new))
        im = shot(f"8-crash-{when}")
        ui.check(f"crash {when}: it shows the lock screen, not the saver", all(shows_lock(im, b) for b in displays(im)))
        if due:
            password()
            ui.check("crash after: the password opens it", until(lambda: not locked(), 10))
        else:
            wake()
            ui.check("crash before: the pointer still ends the grace time", until(lambda: not locked(), 3))
        time.sleep(1)
    keep = f"{THEME}/saver/LockSaver.qml"
    for name, text in (("syntax", "Item { {{{"), ("missing type", "import QtQuick\nNoSuchThing {}"), ("throws", "import QtQuick\nItem { Component.onCompleted: boom() }")):
        shutil.copy(keep, keep + ".kept")
        with open(keep, "w") as f:
            f.write(text)
        try:
            timing(idle=2, grace=5)
            started(f"broken saver ({name})")
            time.sleep(5)
            im = shot(f"9-broken-{name.replace(' ', '-')}")
            ui.check(f"broken saver ({name}): the lock screen is there", all(shows_lock(im, b) for b in displays(im)))
            password()
            ui.check(f"broken saver ({name}): the password opens it", until(lambda: not locked(), 8))
        finally:
            shutil.move(keep + ".kept", keep)
        time.sleep(1)


def case_hang():
    keep = f"{THEME}/saver/LockSaver.qml"
    shutil.copy(keep, keep + ".kept")
    text = open(keep).read()
    broken = text.replace("opacity: shown && !over ? 1 : 0", "opacity: 1").replace("SaverState.ended = true", "").replace("over = true  ", "null  ")
    assert broken != text
    try:
        with open(keep, "w") as f:
            f.write(broken)
        timing(idle=2, grace=5)
        started("hang")
        time.sleep(5)
        ui.key(57, 1.5)
        im = shot("9-hang")
        ui.check("hang: the lock screen takes the saver away by itself", any(not shows_saver(im, b) for b in displays(im)))
        password()
        ui.check("hang: the password opens it", until(lambda: not locked(), 8))
    finally:
        shutil.move(keep + ".kept", keep)


def kscreen(*what):
    subprocess.run(["kscreen-doctor", *what], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=20)


def case_displays():
    timing(idle=2, grace=6)
    started("displays")
    time.sleep(6)
    before = greeter()
    kscreen("output.Virtual-1.disable")
    time.sleep(2)
    im = shot("10-one-gone")
    ui.check("displays: one unplugged, the other goes on", locked() and im.width == W and shows_saver(im, (0, 0, W, H)), im.size)
    kscreen("output.Virtual-1.enable", f"output.Virtual-1.position.{W},0")
    time.sleep(3)
    im = shot("11-back")
    ui.check("displays: back, and nothing of the desktop on it", im.width == 2 * W and all(shows_saver(im, b) or shows_lock(im, b) for b in displays(im)), im.size)
    ui.check("displays: the same greeter all along", greeter() == before)
    ui.key(57, 1.2)
    kscreen("output.Virtual-1.disable")
    time.sleep(1.5)
    kscreen("output.Virtual-1.enable", f"output.Virtual-1.position.{W},0")
    time.sleep(3)
    im = shot("12-after-the-end")
    ui.check("displays: one plugged in after the end doesn't start it again", not any(shows_saver(im, b) for b in displays(im)))
    password()
    ui.check("displays: the password opens it", until(lambda: not locked(), 8))
    time.sleep(1)
    shell_conf(displays="main")
    timing(idle=2, grace=60)
    started("main display")
    im = shot("13-main-only")
    state = ["black" if dark(im, b) else "saver" if shows_saver(im, b) else "?" for b in displays(im)]
    ui.check("displays: only the main one shows it", sorted(state) == ["black", "saver"], state)
    wake(W + 300 if state[1] == "black" else 300)
    ui.check("displays: the pointer on the black one ends it", until(lambda: not locked(), 2))
    shell_conf(displays="all")


def case_pictures():
    rest = shot("18-pictures-desktop")
    means = {}
    for variant in ("light", "dark", "time"):
        shell_conf(variant=variant)
        time.sleep(1.5)
        timing(idle=2, grace=60)
        started(f"pictures, {variant}")
        im = shot(f"18-pictures-{variant}")
        means[variant] = ImageStat.Stat(im.convert("L")).mean[0]
        wake()
        until(lambda: not locked(), 2)
        time.sleep(1)
    shell_conf(variant="desktop")
    hour = time.localtime().tm_hour
    print("     mean brightness:", {k: round(v) for k, v in means.items()}, "desktop", round(ImageStat.Stat(rest.convert("L")).mean[0]))
    ui.check("pictures: light is the light one", means["light"] > means["dark"] + 25)
    if not 6 <= hour < 8 and not 18 <= hour < 20:
        ui.check("pictures: by the time of day", abs(means["time"] - means["light" if 8 <= hour < 18 else "dark"]) < 6, hour)


def case_hand():
    shell_conf(enabled="false")
    timing(auto=False, grace=60)
    assert not locked()
    ui.shell("Session", "screensaver")
    started("by hand")
    running("by hand", "14-hand")
    ui.check("by hand: the lock is the strict one", "--immediateLock" in arguments(greeter()))
    ui.key(57, 1.2)
    ui.check("by hand: needs the password", locked())
    password()
    ui.check("by hand: the password opens it", until(lambda: not locked(), 8))
    time.sleep(1)
    saver("Lock")
    started("Lock Screen")
    im = shot("15-lock-screen")
    ui.check("Lock Screen shows no saver", all(shows_lock(im, b) for b in displays(im)))
    password()
    ui.check("Lock Screen: the password opens it", until(lambda: not locked(), 8))
    time.sleep(1)
    conf(f"{CONFIG}/shelf/shell.conf", "HotCorners", topLeft="screen-saver")
    time.sleep(1.5)
    ui.pointer("move", 200, 200, "wait", 100, *sum((["move", max(0, 200 - 10 * i), max(0, 200 - 10 * i), "wait", 12] for i in range(70)), []))
    started("hot corner")
    running("hot corner", "16-corner")
    conf(f"{CONFIG}/shelf/shell.conf", "HotCorners", topLeft="")
    ui.key(57, 1.2)
    password()
    ui.check("hot corner: the password opens it", until(lambda: not locked(), 8))
    ui.pointer("move", W // 2, H // 2)
    shell_conf(enabled="true")


def case_off():
    shell_conf(enabled="false")
    timing(idle=2, grace=6)
    started("off")
    im = shot("17-off")
    ui.check("off: the lock screen, as before", all(shows_lock(im, b) for b in displays(im)))
    wake()
    until(lambda: not locked(), 2)
    shell_conf(enabled="true")


def typing(n):
    shell_conf(enabled="false")
    timing(auto=False)
    bad = []
    for i in range(n):
        saver("Lock")
        until(greeter, 5)
        time.sleep(3)
        password()
        if not until(lambda: not locked(), 8):
            bad.append(i)
            shot(f"typing-failed-{i}")
            unlock()
        time.sleep(0.7)
    ui.check("the password opens a lock screen without the saver", not bad, bad)
    shell_conf(enabled="true")


def ticks(pid):
    f = stat(pid)
    return (int(f[12]) + int(f[13])) / os.sysconf("SC_CLK_TCK")


def memory(pid):
    out = {}
    for line in open(f"/proc/{pid}/status"):
        if line.startswith(("VmRSS", "RssAnon")):
            out[line.split(":")[0]] = int(line.split()[1]) / 1024
    try:
        for line in open(f"/proc/{pid}/smaps_rollup"):
            if line.startswith("Pss:"):
                out["Pss"] = int(line.split()[1]) / 1024
        seen = {}
        for fd in os.listdir(f"/proc/{pid}/fdinfo"):
            text = open(f"/proc/{pid}/fdinfo/{fd}").read()
            client = [x.split()[1] for x in text.splitlines() if x.startswith("drm-client-id")]
            if client:
                seen[client[0]] = sum(int(x.split()[1]) for x in text.splitlines() if x.startswith(("drm-total-", "drm-memory-"))) / 1024
        out["gpu"] = sum(seen.values())
    except OSError:
        pass   # the greeter lets nobody look
    return {k: round(v, 1) for k, v in out.items()}


def frames(seconds):
    o = dbus.Interface(bus.get_object("org.kde.KWin", "/ShelfFrames", introspect=False), "org.shelf.Frames")
    g = greeter()
    a, k, s = g and ticks(g), ticks(KWIN), ticks(SHELL)
    o.Start()
    time.sleep(seconds)
    r = json.loads(o.Stop())
    pc = lambda now, then: round(100 * (now - then) / seconds, 2)   # noqa: E731
    return {"redraws/s": [round(x["frames"] / seconds, 1) for x in r["outputs"]], "greeter %": g and pc(ticks(g), a), "kwin %": pc(ticks(KWIN), k),
            "shell %": pc(ticks(SHELL), s)}


def case_cost():
    unlock()
    time.sleep(5)
    print("     not running:", frames(20))
    timing(idle=2, grace=60)
    started("cost")
    r = frames(30)
    print("     running:", r, "greeter MB:", memory(greeter()))
    ui.check("cost: at most 30 redraws a second", max(r["redraws/s"]) <= 30.5, r["redraws/s"])
    ui.check("cost: and it does move", min(r["redraws/s"]) > 15)
    if os.environ.get("SAVER_DPMS"):   # KWin's virtual displays never turn off: saver-dpms.sh
        kscreen("--dpms", "off")
        time.sleep(3)
        r = frames(20)
        print("     displays off:", r)
        ui.check("cost: nothing is drawn with the displays off", max(r["redraws/s"], default=0) < 1 and r["greeter %"] < 0.5, r)
        kscreen("--dpms", "on")
        time.sleep(2)
        r = frames(5)
        ui.check("cost: goes on when they are back", locked() and max(r["redraws/s"]) > 15, r["redraws/s"])
    unlock()
    shell_conf(enabled="false")
    timing(idle=2, grace=60)
    started("cost, plain lock screen")
    print("     lock screen without the saver:", frames(20), "greeter MB:", memory(greeter()))
    unlock()
    shell_conf(enabled="true")


def many(n, on):
    unlock()
    shell_conf(enabled=str(on).lower())
    timing(idle=1.2, grace=60)
    rows, missed = [], 0
    for i in range(n + 1):
        if not until(locked, 10):
            missed += 1
        time.sleep(2.8)   # greeter, hold and fade
        if i % 20 == 0:
            rows.append((i, memory(KWIN), memory(SHELL)))
            print(f"     {i:4} kwin {rows[-1][1]} shell {rows[-1][2]}", flush=True)
        wake(300 + i % 50)
        if not until(lambda: not locked(), 3):
            missed += 1
    ui.check(f"{n} starts and stops{'' if on else ' without the saver'}: every one started and ended", missed == 0, missed)
    # the first ones fill caches: growth is counted from the 40th
    base, last = rows[min(2, len(rows) - 1)], rows[-1]
    for name, k in (("KWin", 1), ("shell", 2)):
        grown = {key: round(last[k][key] - base[k][key], 1) for key in last[k]}
        ui.check(f"{n} starts and stops: {name}'s memory", grown["RssAnon"] < 8 and grown.get("gpu", 0) < 8, f"grown by {grown} MB since the {base[0]}th")
    unlock()
    shell_conf(enabled="true")


for _ in range(60):   # KWin may lock a fresh session by itself
    time.sleep(0.5)
    if not locked():
        break
else:
    password()
time.sleep(5)
ui.hold_pointer()
ui.pointer("move", W // 2, H // 2)
timing(auto=False)
saver("Lock")
until(greeter, 5)
time.sleep(4)
LOCK = shot("ref-lock")
ui.key(42, 0.5)
password()
ui.check("set-up: the sandbox's own password opens the nested session", until(lambda: not locked(), 8))
assert not locked()
time.sleep(2)
for c in CASES:
    name, _, n = c.partition(":")
    print(f"--- {c}", flush=True)
    try:
        typing(int(n or 20)) if name == "typing" else many(int(n or 200), name == "run") if name in ("run", "plain") else globals()["case_" + name]()
    except Exception as e:   # noqa: BLE001  (the other cases still count)
        ui.check(f"{c}: ran to its end", False, repr(e))
    if not unlock():
        ui.check(f"{c}: can be unlocked afterwards", False)
        break
ui.finish()
