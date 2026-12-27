#!/usr/bin/env python3
"""Typing on the login screen: the real SDDM greeter on a private X server, talking to a stand-in daemon in this script. It
never reaches the real SDDM, PAM or an account; the stand-in only writes down what it was asked to try.
  tools/dev/login-typing.py <theme-dir> [out.png]
The theme dir must hold LoginScreen.qml beside Main.qml (an installed theme, or `cmake --install`)."""
import ctypes as C
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

THEME = os.path.abspath(sys.argv[1])
OUT = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else None
W, H, DISPLAY = 1440, 900, ":78"

if os.environ.get("LOGIN_TYPING_INNER") != "1":   # own compositor for Xwayland, own runtime dir and bus
    t = tempfile.mkdtemp(prefix="login-typing-")
    env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY")}
    env.update(LOGIN_TYPING_INNER="1", XDG_RUNTIME_DIR=t, XDG_CONFIG_HOME=t, XDG_CACHE_HOME=t, HOME=t)
    os.chmod(t, 0o700)
    try:
        sys.exit(subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), "test-bus.sh"), "kwin_wayland", "--virtual",
                                 "--no-lockscreen", "--no-global-shortcuts", "--width", str(W), "--height", str(H), "--socket", "wl-login",
                                 "--exit-with-session", f"{sys.executable} {os.path.abspath(__file__)} " + " ".join(sys.argv[1:])],
                                env=env, stderr=open(t + "/kwin.log", "w")).returncode)
    finally:
        shutil.rmtree(t, ignore_errors=True)

TMP = os.environ["XDG_RUNTIME_DIR"]
X, XT = C.CDLL("libX11.so.6"), C.CDLL("libXtst.so.6")
X.XOpenDisplay.restype = C.c_void_p
CODES = {c: k + 8 for row, base in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44), ("1234567890", 2)) for k, c in enumerate(row, base)}
RETURN, SHIFT, ALTGR, ESC, BACKSPACE = 36, 50, 108, 9, 22
LOGIN, FAILED = 1, 3                        # sddm's GreeterMessages and DaemonMessages
failures = []


class Daemon(threading.Thread):
    """answers every try with "failed", after `slow` seconds"""

    def __init__(self):
        super().__init__(daemon=True)
        self.tried, self.slow = [], 0.0
        self.path = TMP + "/sddm"
        self.server = socket.socket(socket.AF_UNIX)
        self.server.bind(self.path)
        self.server.listen()
        self.start()

    def run(self):
        while True:
            c = self.server.accept()[0]
            threading.Thread(target=self.serve, args=(c,), daemon=True).start()

    def serve(self, c):
        while data := c.recv(65536):
            if struct.unpack(">I", data[:4])[0] != LOGIN:
                continue
            at, words = 4, []
            for _ in range(2):              # QString: length in bytes, UTF-16BE
                n = struct.unpack(">I", data[at:at + 4])[0]
                n = 0 if n == 0xFFFFFFFF else n
                words.append(data[at + 4:at + 4 + n].decode("utf-16-be"))
                at += 4 + n
            self.tried.append(words[1])
            time.sleep(self.slow)
            c.sendall(struct.pack(">I", FAILED))


def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{f': {detail}' if detail != '' else ''}", flush=True)
    if not ok:
        failures.append(name)


def burst(keys, gap=0.0):
    t = time.time()
    for *mods, k in keys:
        for m in mods:
            XT.XTestFakeKeyEvent(d, m, 1, 0)
        XT.XTestFakeKeyEvent(d, k, 1, 0)
        XT.XTestFakeKeyEvent(d, k, 0, 0)
        for m in mods:
            XT.XTestFakeKeyEvent(d, m, 0, 0)
        X.XSync(d, 0)
        time.sleep(gap)
    return round((time.time() - t) * 1000)


def strokes(text):
    return [((SHIFT,) if c.isupper() else ()) + (CODES[c.lower()],) for c in text]


def until(what, secs):
    end = time.time() + secs
    while not what() and time.time() < end:
        time.sleep(0.02)
    return what()


def expect(name, want):
    until(lambda: len(daemon.tried) >= len(want), 5)
    time.sleep(0.3)
    check(name, daemon.tried == want, "" if daemon.tried == want else f"SDDM got {daemon.tried}, not {want}")
    time.sleep(daemon.slow + 0.8)
    burst([(BACKSPACE,)] * 25)
    daemon.tried.clear()
    daemon.slow = 0.0


RET = (RETURN,)
daemon = Daemon()
server = subprocess.Popen(["Xwayland", DISPLAY, "-geometry", f"{W}x{H}", "-ac", "-noreset"], env={**os.environ, "WAYLAND_DISPLAY": "wl-login"},
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
greeter = None
log = open(TMP + "/greeter.log", "w")
try:
    d = None
    for _ in range(100):
        d = X.XOpenDisplay(DISPLAY.encode())
        if d:
            break
        time.sleep(0.05)
    d = C.c_void_p(d)
    XT.XTestFakeMotionEvent(d, -1, 300, 300, 0)
    X.XSync(d, 0)
    env = {**os.environ, "DISPLAY": DISPLAY, "QT_QPA_PLATFORM": "xcb", "QT_QUICK_BACKEND": "software", "LANG": "C.UTF-8", "QT_FORCE_STDERR_LOGGING": "1"}
    greeter = subprocess.Popen(["sddm-greeter-qt6", "--socket", daemon.path, "--theme", THEME], env=env, stdout=log, stderr=log)
    time.sleep(4)
    ms = burst(strokes("Quiz789") + [RET])
    expect(f"the first keys after boot, blind and fast ({ms} ms)", ["Quiz789"])
    burst(strokes("quiz"), 0.15)
    burst([RET])
    expect("typed slowly", ["quiz"])
    for wait in (0, 0.06, 0.15, 0.26, 0.4):
        burst(strokes("wrong") + [RET])
        time.sleep(wait)
        burst(strokes("right"))
        time.sleep(0.9)
        burst([RET])
        expect(f"typed {wait * 1000:.0f} ms after a wrong password", ["wrong", "right"])
    daemon.slow = 1.5
    burst(strokes("wrong") + [RET])
    time.sleep(0.3)
    burst(strokes("ri"))
    time.sleep(1.7)
    burst(strokes("ght") + [RET])
    expect("begun while the last one is checked", ["wrong", "right"])
    # SDDM drops a login without a word while its helper still ends the last one: Return waits for the answer
    daemon.slow = 1.5
    burst(strokes("wrong") + [RET] + strokes("right") + [RET])
    time.sleep(2.2)
    check("Return during a check sends nothing", daemon.tried == ["wrong"], daemon.tried)
    burst([RET])
    expect("the password typed meanwhile is still there for the next Return", ["wrong", "right"])
    burst(strokes("wrong") + [RET, RET, RET])
    expect("Return again and again is one try", ["wrong"])
    burst([(k,) for k in (RETURN, 104, 113, 114, 111, 116, SHIFT, 37, 64, ALTGR, 71, 172, 171)], 0.03)   # Enter, arrows, modifiers, F5, media
    burst(strokes("quiz"))
    burst([(ESC,)])
    burst(strokes("right") + [RET])
    expect("Return, arrows, modifiers, media keys and Escape type nothing", ["right"])
    subprocess.run(["setxkbmap", "-display", DISPLAY, "de"], check=True, stderr=subprocess.DEVNULL)
    time.sleep(1)
    for _ in range(4):   # 15 ms a key: with none at all Qt can put a composed letter before plain ones (docs/lock-screen-typing.md)
        ms = burst([(21,), (26,), (ALTGR, 24), (20,), (49,), (38,), (ALTGR, 26)] + [RET], 0.015)
        expect(f"German: dead keys and AltGr ({ms} ms)", ["é@ßâ€"])
    subprocess.run(["setxkbmap", "-display", DISPLAY, "us"], check=True, stderr=subprocess.DEVNULL)
    burst(strokes("quiz"))
    time.sleep(0.5)
    if OUT:
        subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "kwin-capture.py"), OUT],
                       env={**os.environ, "WAYLAND_DISPLAY": "wl-login"}, stdout=subprocess.DEVNULL)
    log.flush()
    text = open(log.name).read()
    check("no password in the greeter's log", not any(p in text for p in ("Quiz789", "quiz", "right", "é@ß")))
finally:
    for p in (greeter, server):
        if p:
            p.kill()
            p.wait()
print("RESULT", "FAILED: " + ", ".join(failures) if failures else "ok", flush=True)
sys.exit(bool(failures))
