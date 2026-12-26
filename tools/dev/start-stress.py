#!/usr/bin/env python3
"""Can a login end without menu bar and Dock? Starts KWin and `shelf-shell --replace` together, as systemd does, again and again:
with KWin late, silent or gone in the middle, no screen that draws, a driver that is missing, broken or only software, and with
the shell told to quit at any moment. Every run has a bus, a home and a virtual display of its own; nothing reaches the session.

  python3 tools/dev/start-stress.py <out-dir> <prefix> [--runs 20] [--only case,case]

<prefix>: an installed tree (cmake --install build --prefix <prefix>, or the packages unpacked: <dir>/usr).
Prints one line per case; what a failed run said is in <out-dir>/<case>-<n>/."""
import argparse
import json
import os
import random
import re
import resource
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

LATE = 30   # s: on a busy computer
SURFACES = {"shelf-desktop", "shelf-menubar", "shelf-dock"}
# Mesa and Vulkan as a broken update leaves them. __EGL_VENDOR...: no EGL at all
NO_EGL = {"__EGL_VENDOR_LIBRARY_FILENAMES": "/nonexistent.json"}
# A driver that fails only in the thread of prewarm.cpp, where nothing but that thread calls it
BAD_THREAD = """
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <unistd.h>
unsigned eglInitialize(void *d, int *a, int *b)
{
    static unsigned (*real)(void *, int *, int *);
    if (gettid() != getpid() && getenv("BAD_THREAD")) {
        if (*getenv("BAD_THREAD") == 'h') for (;;) sleep(1000);
        abort();
    }
    if (!real) real = (unsigned (*)(void *, int *, int *))dlsym(RTLD_NEXT, "eglInitialize");
    return real(d, a, b);
}
"""
CASES = {
    "together": {},
    "kwin late 3 s": {"stop": 3},
    "kwin late 22 s": {"stop": 22, "runs": 2},   # past the 20 s after which the thread gives its connection back
    "kwin never answers": {"stop": -1, "quit": (1, 4), "runs": 5, "drawn": False},
    "kwin crashes in the middle": {"kill": (0.0, 1.5), "restarts": 4},   # its wrapper starts it again, on the same socket
    "kwin crashes before the first frame": {"kill": (0.0, 0.15), "after": "QML loaded", "restarts": 4, "runs": 15},
    "kwin crashes later": {"kill": (8, 10), "restarts": 4, "runs": 8, "stay": 24},
    "quit in the middle": {"quit": (0.0, 1.5), "drawn": False},
    "screens off": {"dpms": True, "drawn": None, "runs": 5},   # no frame ever comes: what waits for one must start all the same
    "software": {"env": {"LIBGL_ALWAYS_SOFTWARE": "1"}, "runs": 5},
    "scene graph in software": {"env": {"QT_QUICK_BACKEND": "software"}, "runs": 5},
    "no vulkan": {"env": {"VK_DRIVER_FILES": "/nonexistent.json", "VK_ICD_FILENAMES": "/nonexistent.json"}, "runs": 5},
    "no such driver": {"env": {"MESA_LOADER_DRIVER_OVERRIDE": "nothing"}, "runs": 5},
    "no EGL": {"env": NO_EGL, "runs": 5, "restarts": 4},   # restarts: as systemd does it, no more than five starts a minute
    "driver thread crashes": {"env": {"BAD_THREAD": "crash"}, "runs": 5, "restarts": 4},
    "driver thread hangs": {"env": {"BAD_THREAD": "hang"}, "runs": 5},
}


# stands in for ksplashqml: the login's picture stays up for 30 s if nobody tells it that the desktop is there
SPLASH = """
import sys, dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
class S(dbus.service.Object):
    @dbus.service.method("org.kde.KSplash", in_signature="s")
    def setStage(self, stage):
        open(sys.argv[1], "a").write(stage + chr(10))
name = dbus.service.BusName("org.kde.KSplash", bus)
S(bus, "/KSplash")
GLib.MainLoop().run()
"""


def on_screen(out):
    """what KWin really shows of the shell on its displays: desktop, menu bar and Dock on each"""
    code = ("print(JSON.stringify(workspace.screens.map(s => workspace.windowList().filter(w => String(w.resourceClass).includes('shelf') && !w.deleted"
            " && w.output === s).length)))")
    p = subprocess.run(["bash", str(Path(__file__).with_name("kwin-js.sh")), str(out / "kwin.log"), code], capture_output=True, text=True, timeout=30)
    try:
        return json.loads(p.stdout.strip().splitlines()[-1])
    except (ValueError, IndexError):
        return []


def inner(a, case, out):
    """inside the private bus: one start. Returns "" or what was wrong."""
    c = CASES[case]
    env = os.environ
    log = (out / "shell.log").open("w")
    kwin = subprocess.Popen(["kwin_wayland_wrapper" if "kill" in c else "kwin_wayland", "--virtual", "--no-lockscreen", "--width", "1920", "--height", "1080", "--output-count", "2",
                             *([] if "kill" in c else ["--socket", "start"])], stdout=(out / "kwin.log").open("w"), stderr=subprocess.STDOUT)
    end, sock = time.monotonic() + 15, []
    while not sock and time.monotonic() < end:
        time.sleep(0.002)
        sock = [f for f in Path(env["XDG_RUNTIME_DIR"]).iterdir() if re.fullmatch(r"start|wayland-\d+", f.name)]
    display = sock[0].name
    if c.get("dpms"):
        time.sleep(2)
        subprocess.run(["kscreen-doctor", "--dpms", "off"], env={**env, "WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland"}, timeout=20)
        time.sleep(1)
    if c.get("stop"):
        kwin.send_signal(signal.SIGSTOP)
    splash = subprocess.Popen([sys.executable, "-c", SPLASH, str(out / "splash")])
    preload = {"LD_PRELOAD": str(a.out / "bad-thread.so")} if "BAD_THREAD" in c.get("env", {}) else {}
    start = lambda: subprocess.Popen([f"{a.prefix}/bin/shelf-shell", "--replace"], stdout=log, stderr=subprocess.STDOUT,   # noqa: E731
                                     env={**env, "WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", **preload, **c.get("env", {})})
    shell, restarts = start(), c.get("restarts", 0)
    t0 = time.monotonic()
    wrong = ""
    try:
        if c.get("stop", 0) > 0:
            time.sleep(c["stop"])
            kwin.send_signal(signal.SIGCONT)
        while "after" in c and c["after"] not in (out / "shell.log").read_text(errors="replace") and shell.poll() is None:
            time.sleep(0.01)
        if "kill" in c:
            time.sleep(random.uniform(*c["kill"]))
            for child in Path(f"/proc/{kwin.pid}/task/{kwin.pid}/children").read_text().split():
                os.kill(int(child), signal.SIGKILL)
        if "quit" in c:
            time.sleep(random.uniform(*c["quit"]))
            if case == "quit in the middle" and random.random() < 0.5:   # as a second --replace asks
                subprocess.run(["gdbus", "call", "--session", "--timeout", "3", "--dest", "org.shelf.Shell", "--object-path", "/Shell",
                                "--method", "org.shelf.Shell.Quit"], capture_output=True)
                try:
                    shell.wait(0.2)
                except subprocess.TimeoutExpired:
                    pass
            shell.terminate()
            try:
                shell.wait(LATE)
            except subprocess.TimeoutExpired:
                wrong = f"still there {LATE} s later"
        said = lambda: (out / "shell.log").read_text(errors="replace")   # noqa: E731
        if c.get("drawn", True) is not False:
            seen = lambda: set(re.findall(r"startup: (shelf-\w+) first frame", said()))   # noqa: E731
            end = time.monotonic() + (6 if "kill" in c or c.get("drawn", True) is None else 25)

            def again():
                """systemd's Restart=on-failure"""
                nonlocal shell, restarts, end
                if shell.poll() and restarts:
                    restarts -= 1
                    time.sleep(1)
                    shell, end = start(), time.monotonic() + 25
            while not SURFACES <= seen() and time.monotonic() < end and (shell.poll() is None or restarts):
                again()
                time.sleep(0.05)
            (out / "took").write_text(f"{time.monotonic() - t0:.2f}")
            if c.get("drawn", True):   # after a KWin crash the surfaces are new ones, which the trace doesn't know
                end = time.monotonic() + 15
                while (there := on_screen(out)) != [3, 3] and time.monotonic() < end:
                    again()
                    time.sleep(0.5)
                if there != [3, 3]:
                    wrong = f"surfaces on the displays: {there}, first frames of {sorted(seen())}"
                end = time.monotonic() + 5
                while not (out / "splash").exists() and time.monotonic() < end:
                    time.sleep(0.1)
                if not (out / "splash").exists():
                    wrong = wrong or "the login picture was never told that the desktop is there"
            (out / "restarts").write_text(str(c.get("restarts", 0) - restarts))
            if shell.poll() is None and "stay" in c:   # kwinwatch.h ends a shell that doesn't draw again; not one that does
                time.sleep(c["stay"])
                if shell.poll() is not None:
                    wrong = wrong or "ended itself though it had drawn again"
            if shell.poll() is None:
                time.sleep(random.choice((0, 0.3, 2.5)))   # the driver thread ends meanwhile
                if "shortcuts took" not in said():
                    time.sleep(3)
                if "shortcuts took" not in said():
                    wrong = wrong or "never registered its shortcuts"
        code = shell.poll()
        if code is not None and code < 0 and code != -signal.SIGTERM:
            wrong = f"crashed: {signal.Signals(-code).name}"
        elif code is None:
            shell.terminate()
            code = shell.wait(LATE)
            if code not in (0, -signal.SIGTERM):
                wrong = wrong or f"ended with {code}"
        (out / "code").write_text(str(code))
    finally:
        splash.kill()
        for p in (shell, kwin):
            if p.poll() is None:
                p.send_signal(signal.SIGCONT)
                p.terminate() if p is kwin and "kill" in c else p.kill()   # the wrapper takes KWin with it
                p.wait()
    return wrong


def run(a, case, n):
    out = a.out / f"{re.sub(r'[^a-zA-Z0-9]+', '-', case)}-{n}"
    shutil.rmtree(out, ignore_errors=True)
    for d in ("config", "runtime", "data", "home", "desktop"):
        (out / d).mkdir(parents=True)
    (out / "runtime").chmod(0o700)
    cache = a.out / "cache"   # shader, font and QML caches stay, as on a used computer
    cache.mkdir(exist_ok=True)
    env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "WAYLAND_SOCKET", "XDG_ACTIVATION_TOKEN")}
    libs = [str(d) for d in (a.prefix / "lib", a.prefix / "lib/qt6/plugins", a.prefix / "lib/qt6/qml")]
    env.update(HOME=str(out / "home"), XDG_CONFIG_HOME=str(out / "config"), XDG_DATA_HOME=str(out / "data"), XDG_CACHE_HOME=str(cache),
               XDG_STATE_HOME=str(out / "home"), XDG_RUNTIME_DIR=str(out / "runtime"), LANG="C.UTF-8", SHELF_SESSION="1",
               XDG_CURRENT_DESKTOP="KDE", KDE_FULL_SESSION="true", KDE_SESSION_VERSION="6", SHELF_TRACE_STARTUP="1", QT_WAYLAND_RECONNECT="1", QT_FORCE_STDERR_LOGGING="1", QT_LOGGING_RULES="kwin_scripting=true",
               SHELF_AGENT_CLAUDE="/nonexistent/claude", LD_LIBRARY_PATH=libs[0], QT_PLUGIN_PATH=libs[1], QML_IMPORT_PATH=libs[2],
               XDG_DATA_DIRS=f"{a.prefix}/share:/usr/local/share:/usr/share", XDG_CONFIG_DIRS="/etc/xdg/shelf:/etc/xdg",
               SHELF_RECENT_HISTORY=str(out / "data/recent.json"), SHELF_RECENT_XBEL=str(out / "data/recent.xbel"),
               DBUS_SYSTEM_BUS_ADDRESS="unix:path=/nonexistent")   # never the real logind
    (out / "config/user-dirs.dirs").write_text(f'XDG_DESKTOP_DIR="{out}/desktop"\n')
    p = subprocess.run([str(Path(__file__).resolve().parent / "test-bus.sh"), sys.executable, __file__, str(a.out), str(a.prefix), "--inner", case, str(out), "--seed", str(a.seed + n)],
                       env=env, capture_output=True, text=True, timeout=120)
    (out / "run.log").write_text(p.stdout + p.stderr)
    m = re.search(r"^WRONG (.*)$", p.stdout, re.M)
    return m[1] if m else "" if "FINE" in p.stdout else "the test itself broke, see run.log"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", type=Path)
    ap.add_argument("prefix", type=Path)
    ap.add_argument("--runs", type=int, default=20)
    ap.add_argument("--only", default="")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--inner", nargs=2)
    a = ap.parse_args()
    a.out, a.prefix = a.out.resolve(), a.prefix.resolve()
    resource.setrlimit(resource.RLIMIT_CORE, (1, 1))   # 1: the kernel hands nothing to systemd-coredump, so no entry in the owner's record
    if a.inner:
        random.seed(a.seed)
        wrong = inner(a, a.inner[0], Path(a.inner[1]))
        print(f"WRONG {wrong}" if wrong else "FINE", flush=True)
        return 0
    a.out.mkdir(parents=True, exist_ok=True)
    (a.out / "bad-thread.c").write_text(BAD_THREAD)
    subprocess.run(["cc", "-shared", "-fPIC", "-o", a.out / "bad-thread.so", a.out / "bad-thread.c"], check=True)
    bad = 0
    for case in CASES:
        if a.only and case not in a.only.split(","):
            continue
        n = min(a.runs, CASES[case].get("runs", a.runs))
        wrong = [(i, w) for i in range(n) if (w := run(a, case, i))]
        bad += len(wrong)
        print(f"{'FAIL' if wrong else 'ok  '} {case}: {n - len(wrong)} of {n}" + "".join(f"\n       {i}: {w}" for i, w in wrong), flush=True)
    print(f"RESULT {'FAILED' if bad else 'ok'}")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
