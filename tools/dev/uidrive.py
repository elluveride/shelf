"""Helpers for click-level checks inside a kwin-shot.sh scenario (SHOT_PRE_CMD / SHOT_APP_CMD scripts): real pointer and
keyboard through tools/dev/fakeinput, captures through kwin-capture.py, and what netmock's mocks were called with.
Needs UIDRIVE_BUILD (build dir) and UIDRIVE_OUT (captures go there)."""
import atexit
import glob
import json
import os
import socket
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD, OUT = os.environ["UIDRIVE_BUILD"], os.environ["UIDRIVE_OUT"]
SHIFT = 42
CODES = {c: k for row, base in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44), ("1234567890", 2))
         for k, c in enumerate(row, base)}
CODES.update({".": 52, "-": 12, " ": 57})
RETURN, ESC, TAB, BACKSPACE, META, DOWN = 28, 1, 15, 14, 125, 108
failures = []


def pointer(*cmd):
    subprocess.run([f"{BUILD}/bin/shelf-fakeinput", *map(str, cmd)], check=True)


def hold_pointer():
    """Keep a fake pointer plugged in for the whole script. The nested KWin has one only while fakeinput runs, and a
    pointer that vanishes sends no leave events: hover handlers stay stuck, pointer locks and scrolls end."""
    p = subprocess.Popen([f"{BUILD}/bin/shelf-fakeinput", "wait", "3600000"])
    atexit.register(p.kill)
    time.sleep(0.2)


def move(x, y, settle=0.25):
    pointer("move", x - 3, y - 2, "wait", 40, "move", x, y)
    time.sleep(settle)


def click(x, y, settle=0.5):
    pointer("move", x - 3, y - 2, "wait", 60, "move", x, y, "wait", 80, "click")
    time.sleep(settle)


def key(code, settle=0.3):
    pointer("key", code)
    time.sleep(settle)


def type_text(text):
    cmd = []
    for c in text:
        k = CODES[c.lower()]
        cmd += ["keydown", SHIFT, "key", k, "keyup", SHIFT] if c.isupper() else ["key", k]
    pointer(*cmd)
    time.sleep(0.3)


def capture(name, cursor=False):
    path = f"{OUT}/{name}.png"
    subprocess.run([sys.executable, f"{HERE}/kwin-capture.py", path, *["--cursor"][:cursor]], check=True, stdout=subprocess.DEVNULL)
    return path


def glass(prop):
    """a property of shelf-glass (org.shelf.Glass)"""
    out = subprocess.run(["busctl", "--user", "--json=short", "get-property", "org.kde.KWin", "/ShelfGlass", "org.shelf.Glass", prop],
                         check=True, capture_output=True, text=True).stdout
    return json.loads(out)["data"]


def effects_active():
    out = subprocess.run(["busctl", "--user", "--json=short", "get-property", "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", "activeEffects"],
                         check=True, capture_output=True, text=True).stdout
    return json.loads(out)["data"]


def wait_for(test, secs):
    end = time.time() + secs
    while not test():
        if time.time() > end:
            return False
        time.sleep(0.1)
    return True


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


def wake_xwayland():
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


def shell(method, *args):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Shell", "--object-path", "/Shell",
                    "--method", "org.shelf.Shell." + method, *map(str, args)], check=True, stdout=subprocess.DEVNULL)


def kwin_js(code):
    """print() output of a KWin script in the nested session (kwin-js.sh; the log sits next to its XDG_RUNTIME_DIR)."""
    shot = os.path.dirname(os.environ["XDG_RUNTIME_DIR"].rstrip("/"))
    log = max(glob.glob(f"{shot}/kwin-*.log"), key=os.path.getmtime)
    return subprocess.run(["bash", f"{HERE}/kwin-js.sh", log, code], check=True, capture_output=True, text=True).stdout.strip()


def quit_apps(*names):
    """Ends the apps of THIS nested session only. Never pkill by name: the developer's own Finder or TextEdit has the same."""
    mine = b"XDG_RUNTIME_DIR=" + os.environ["XDG_RUNTIME_DIR"].encode()
    for d in glob.glob("/proc/[0-9]*"):
        try:
            if os.path.basename(os.readlink(d + "/exe")) in names and mine in open(d + "/environ", "rb").read().split(b"\0"):
                os.kill(int(d[6:]), 15)
        except OSError:
            pass   # gone, or not ours to read


def window(match, wait=10):
    """[x, y, w, h] of the window whose app id or title contains `match`, or None."""
    code = ('for (const w of workspace.windowList()) if (!w.deleted && (w.resourceClass + " " + w.caption).includes(%s)) '
            '{ const g = w.frameGeometry; print(JSON.stringify([g.x, g.y, g.width, g.height])); break }' % json.dumps(match))
    end = time.time() + wait
    while True:
        out = kwin_js(code)
        if out:
            return json.loads(out.splitlines()[-1])
        if time.time() > end:
            return None
        time.sleep(0.3)


def active_window():
    return kwin_js('print(workspace.activeWindow ? workspace.activeWindow.resourceClass + "|" + workspace.activeWindow.caption : "none")')


def mock_calls(member, service="org.freedesktop.NetworkManager"):
    """Calls the mock on the PRIVATE system bus got with this member name (refuses anything but netmock's bus)."""
    addr = os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"]
    assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] == addr and "/run/dbus/" not in addr
    out = subprocess.run(["busctl", f"--address={addr}", "--json=short", "call", service, "/org/shelf/NetMock",
                          "org.shelf.NetMock", "Calls"], check=True, capture_output=True, text=True).stdout
    return [c for c in json.loads(json.loads(out)["data"][0]) if c["member"] == member]


def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{': ' + str(detail) if detail != '' else ''}", flush=True)
    if not ok:
        failures.append(name)


def finish(crash_ok=()):
    """crash_ok: programs this test crashes on purpose"""
    if os.environ.get("SHELF_CRASH_TAG"):
        import crashes
        found = [c for c in crashes.crashes(os.environ["SHELF_CRASH_TAG"], os.environ["SHELF_CRASH_SINCE"]) if c[0] not in crash_ok]
        if found:
            check("no Shelf program crashed", False, found)
    print(f"RESULT {'FAILED: ' + ', '.join(failures) if failures else 'ok'}", flush=True)
