#!/usr/bin/env python3
"""Can you type the password on the login screen without clicking? Runs the real SDDM greeter (test mode, never logs in)
on a private X server with two monitors and no window manager, as at boot, and types with XTest.
  tools/dev/login-focus.py <theme-dir> [runs] [out.png]
The theme dir must hold LoginScreen.qml beside Main.qml (an installed theme, or `cmake --install`)."""
import ctypes as C
import os
import shutil
import subprocess
import sys
import tempfile
import time

from PIL import Image, ImageChops

THEME, RUNS = os.path.abspath(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 5
OUT = sys.argv[3] if len(sys.argv) > 3 else None
W, H = 1920, 1080
DISPLAY = ":77"

if os.environ.get("LOGIN_FOCUS_INNER") != "1":   # own compositor for Xwayland, own runtime dir and bus
    t = tempfile.mkdtemp(prefix="login-focus-")
    env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY")}
    env.update(LOGIN_FOCUS_INNER="1", XDG_RUNTIME_DIR=t, XDG_CONFIG_HOME=t, XDG_CACHE_HOME=t, HOME=t)
    os.chmod(t, 0o700)
    try:
        sys.exit(subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), "test-bus.sh"), "kwin_wayland", "--virtual", "--no-lockscreen", "--no-global-shortcuts",
                                 "--width", str(2 * W), "--height", str(H), "--socket", "wl-login", "--exit-with-session",
                                 f"{sys.executable} {os.path.abspath(__file__)} " + " ".join(sys.argv[1:])],
                                env=env, stderr=open(t + "/kwin.log", "w")).returncode)
    finally:
        shutil.rmtree(t, ignore_errors=True)

X = C.CDLL("libX11.so.6"); XT = C.CDLL("libXtst.so.6"); XR = C.CDLL("libXrandr.so.2")
X.XOpenDisplay.restype = C.c_void_p
for f in (X.XDefaultRootWindow, X.XInternAtom, X.XStringToKeysym):
    f.restype = C.c_ulong


class Monitor(C.Structure):
    _fields_ = [("name", C.c_ulong), ("primary", C.c_int), ("automatic", C.c_int), ("noutput", C.c_int), ("x", C.c_int), ("y", C.c_int),
                ("w", C.c_int), ("h", C.c_int), ("mw", C.c_int), ("mh", C.c_int), ("outputs", C.c_void_p)]


class Resources(C.Structure):
    _fields_ = [("t", C.c_ulong), ("ct", C.c_ulong), ("ncrtc", C.c_int), ("crtcs", C.c_void_p), ("noutput", C.c_int), ("outputs", C.POINTER(C.c_ulong))]


XR.XRRGetScreenResources.restype = C.POINTER(Resources)


def shot(d, root):
    X.XGetImage.restype = C.c_void_p
    X.XGetImage.argtypes = [C.c_void_p, C.c_ulong, C.c_int, C.c_int, C.c_uint, C.c_uint, C.c_ulong, C.c_int]

    class XImage(C.Structure):
        _fields_ = [("w", C.c_int), ("h", C.c_int), ("xoff", C.c_int), ("fmt", C.c_int), ("data", C.c_void_p), ("bo", C.c_int), ("bu", C.c_int),
                    ("bbo", C.c_int), ("pad", C.c_int), ("depth", C.c_int), ("bpl", C.c_int)]
    i = C.cast(X.XGetImage(d, root, 0, 0, 2 * W, H, 0xFFFFFFFF, 2), C.POINTER(XImage)).contents
    return Image.frombuffer("RGB", (2 * W, H), C.string_at(i.data, i.bpl * i.h), "raw", "BGRX", i.bpl, 1).copy()


def run(pointer, click=None, plugged=(), main=None):
    server = subprocess.Popen(["Xwayland", DISPLAY, "-geometry", f"{2 * W}x{H}", "-ac", "-noreset"], env={**os.environ, "WAYLAND_DISPLAY": "wl-login"},
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    greeter = None
    try:
        d = None
        for _ in range(100):
            d = X.XOpenDisplay(DISPLAY.encode())
            if d:
                break
            time.sleep(0.05)
        d = C.c_void_p(d); root = C.c_ulong(X.XDefaultRootWindow(d))
        res = XR.XRRGetScreenResources(d, root).contents
        for n, x, outputs in ((b"HDMI-1", 0, 1), (b"DP-1", W, 0)):   # the first takes the real output, or its automatic monitor stays too
            m = Monitor(X.XInternAtom(d, n, 0), int(n == main), 0, outputs, x, 0, W, H, 530, 300, C.cast(res.outputs, C.c_void_p))
            XR.XRRSetMonitor(d, root, C.byref(m))
        XT.XTestFakeMotionEvent(d, -1, pointer, H // 2, 0); X.XSync(d, 0)
        greeter = subprocess.Popen(["sddm-greeter-qt6", "--test-mode", "--theme", THEME], stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT,
                                   env={**os.environ, "DISPLAY": DISPLAY, "QT_QPA_PLATFORM": "xcb", "QT_QUICK_BACKEND": "software"})
        time.sleep(3)
        for names in plugged:   # one after the other: which monitors are connected (the first one is the main one)
            for n, x in ((b"HDMI-1", 0), (b"DP-1", W)):
                atom = X.XInternAtom(d, n, 0)
                if n in names:
                    m = Monitor(atom, 0, 0, int(n == names[0]), x, 0, W, H, 530, 300, C.cast(res.outputs, C.c_void_p))
                    XR.XRRSetMonitor(d, root, C.byref(m))
                else:
                    XR.XRRDeleteMonitor(d, root, C.c_ulong(atom))
            X.XSync(d, 0); time.sleep(1.5)
        if click:   # e.g. on the other monitor: the field must keep the keyboard, or get it back
            XT.XTestFakeMotionEvent(d, -1, *click, 0); XT.XTestFakeButtonEvent(d, 1, 1, 0); XT.XTestFakeButtonEvent(d, 1, 0, 0); X.XSync(d, 0)
            time.sleep(0.6)
        before = shot(d, root)
        for c in b"abcdef":
            code = X.XKeysymToKeycode(d, C.c_ulong(c))
            XT.XTestFakeKeyEvent(d, code, 1, 0); XT.XTestFakeKeyEvent(d, code, 0, 0); X.XSync(d, 0); time.sleep(0.05)
        time.sleep(0.6)
        after = shot(d, root)
        changed = []
        for name, x in (("HDMI-1", 0), ("DP-1", W)):    # the password pill: 160 x 28, its top 101 above the bottom edge
            box = (x + W // 2 - 80, H - 101, x + W // 2 + 80, H - 73)
            diff = ImageChops.difference(before.crop(box), after.crop(box)).convert("L").point(lambda v: 255 * (v > 24))
            if diff.histogram()[255] > 60:
                changed.append(name)
        if OUT:
            after.save(OUT)
        return changed
    finally:
        for p in (greeter, server):
            if p:
                p.kill(); p.wait()


bad = 0
FIELD, OTHER = (W // 2, H - 87), (W + W // 2, H // 2)
print("(control) after a click on the field, typing reached", run(W, FIELD) or "nothing: this test can't tell", flush=True)
for i in range(RUNS):
    pointer = (W, W // 2, W + W // 2)[i % 3]   # X starts the pointer in the middle: on the seam of two monitors
    click = OTHER if i % 4 == 3 else None
    got = run(pointer, click)
    bad += not got
    print("ok  " if got else "FAIL", f"pointer at x={pointer}{', clicked the other monitor' if click else ''}: typing reached", got or "nothing", flush=True)
A, B = b"HDMI-1", b"DP-1"
for what, plugged in (("second monitor unplugged", [[A]]), ("main monitor unplugged", [[B]]), ("second out and in again", [[A], [A, B]]), ("main out and in again", [[B], [A, B]])):
    got = run(W, None, plugged)
    bad += not got
    print("ok  " if got else "FAIL", f"{what}: typing reached", got or "nothing", flush=True)
for name in (B, A):   # what session/sddm/login-displays asks for: the main display need not be the first socket
    got = run(W, None, main=name)
    bad += got != [name.decode()]
    print("ok  " if got == [name.decode()] else "FAIL", f"{name.decode()} is the main display: the password field is on", got or "neither", flush=True)
print("RESULT", "FAILED" if bad else "ok", flush=True)
sys.exit(bool(bad))
