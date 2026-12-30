#!/usr/bin/env python3
"""A whole login, again and again, without logging anybody out: a private systemd user manager runs SDDM's session script, startshelf,
startplasma, KWin (virtual displays), the splash, KDE's services and the shell, on private buses and in a home of its own.

  python3 tools/dev/login-session.py <out-dir> <runs> <name>=<prefix>[,VAR=value...] [...]     compare builds, taking turns
  python3 tools/dev/login-session.py <out-dir> cases <prefix> [<case>...]      does it always end in a desktop?

<prefix>: an installed tree (cmake --install build --prefix <prefix>), or /usr for what is installed. VAR=value goes into the login's
environment (SHELF_EARLY_KWIN=0). Missing against the real thing: password and PAM (0.09 s), the greeter's X server, logind, and
KWin's work on real displays (about 0.3 s, docs/spec-status.md). Caches stay between the runs of a build; run 0 doesn't count.
It asks for a high CPU share, so that compilers don't spoil it; start it in a unit with CPUWeight=10000 for startshelf's own part.
LOGIN_QUIET=<s>: before every run wait up to that long for a quiet computer.
LOGIN_NO_GPU=1: without the graphics card (cases only; the times mean nothing then).
The real login is `budgets.sh <build> <out> live`."""
import json
import os
import re
import shutil
import signal
import statistics
import subprocess
import sys
import time
from pathlib import Path

SRC = Path(__file__).resolve().parents[2]
REAL = Path.home()
# sound and power belong to the real session's hardware, Baloo would read the disk, the rest needs a system bus with something on it
MASK = ("pipewire.socket", "pipewire.service", "pipewire-pulse.socket", "pipewire-pulse.service", "wireplumber.service", "plasma-powerdevil.service",
        "kde-baloo.service", "xdg-document-portal.service", "plasma-startupsound.service", "p11-kit-server.socket", "plasma-kwallet-pam.service", "shelf-polkit-agent.service", "shelf-polkit-fallback.service",
        "gpg-agent.socket", "xdg-desktop-portal-gtk.service", "app-powerdevil@autostart.service", "app-baloo_file@autostart.service")
LOCALE = """
import sys, dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib
DBusGMainLoop(set_as_default=True)
P = {"X11Layout": "us", "X11Model": "pc105+inet", "X11Variant": "", "X11Options": "terminate:ctrl_alt_bksp"}
class L(dbus.service.Object):
    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
    def Get(self, i, n): return P[n]
    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="s", out_signature="a{sv}")
    def GetAll(self, i): return P
bus = dbus.SystemBus()
name = dbus.service.BusName("org.freedesktop.locale1", bus)
L(bus, "/org/freedesktop/locale1")
open(sys.argv[1], "w").close()
GLib.MainLoop().run()
"""


class Login:
    def __init__(self, out: Path, prefix: Path, cache: Path, env=None, dropins=None, locale=True, config=None):
        self.out, self.prefix, self.unit = out, prefix, f"shelf-login-test-{os.getpid()}"
        self.started, self.procs = None, []
        if (out / "run/systemd").exists():   # systemd's "inaccessible" files have mode 000
            subprocess.run(["chmod", "-R", "u+rwX", str(out / "run/systemd")], stderr=subprocess.DEVNULL)
        shutil.rmtree(out, ignore_errors=True)
        for d in ("run", "home/Desktop", "config/systemd/user", "config/shelf", "config/kdedefaults", "data/shelf", "state"):
            (out / d).mkdir(parents=True)
        (out / "run").chmod(0o700)
        cache.mkdir(parents=True, exist_ok=True)
        units = out / "config/systemd/user"
        for m in MASK:
            (units / m).symlink_to("/dev/null")
        # nothing of this may reach the owner's journal: his record and his login times are read from there
        (out / "config/systemd/user.conf").write_text("[Manager]\nDefaultStandardOutput=null\nDefaultStandardError=null\nDefaultLimitCORE=1\n")
        libs = "" if str(prefix) == "/usr" else (f"Environment=LD_LIBRARY_PATH={prefix}/lib QT_PLUGIN_PATH={prefix}/lib/qt6/plugins QML_IMPORT_PATH={prefix}/lib/qt6/qml "
                                                   f"XDG_DATA_DIRS={prefix}/share:/usr/local/share:/usr/share\n")
        trace = "Environment=SHELF_TRACE_STARTUP=1 QT_FORCE_STDERR_LOGGING=1 \"QT_MESSAGE_PATTERN=%%{time boot} %%{message}\"\n"
        own = {"plasma-kwin_wayland.service": f"[Service]\n{libs}ExecStart=\nExecStart=/usr/bin/kwin_wayland_wrapper --xwayland --virtual --no-lockscreen --width 1920 --height 1080 "
                                              f"--output-count 2\nStandardOutput=append:{out}/kwin.log\nStandardError=append:{out}/kwin.log\n{trace}",
               "shelf-shell.service": f"[Service]\n{libs}{trace}ExecStart=\nExecStart={prefix}/bin/shelf-shell --replace\nStandardOutput=append:{out}/shell.log\nStandardError=append:{out}/shell.log\n"}
        # systemd forgets a unit that is over, and its times with it
        own["plasma-ksplash.service"] = f"[Service]\nExecStopPost=/bin/sh -c 'cut -d\" \" -f1 /proc/uptime > {out}/splash-gone'\n"
        if str(prefix) != "/usr":
            for u in (prefix / "lib/systemd/user").glob("*.service"):
                if u.name not in MASK and u.name.startswith(("shelf-", "xdg-desktop-portal-shelf")):   # paths in them stay /usr: only shell, KWin's plugins and startshelf are the build's
                    shutil.copy(u, units / u.name)
            for d in (prefix / "lib/systemd/user").glob("plasma-*.service.d"):
                shutil.copytree(d, units / d.name)
        for u, text in [*own.items(), *(dropins or {}).items()]:
            d = units / f"{u}.d"
            d.mkdir(exist_ok=True)
            (d / f"{len(list(d.iterdir()))}0-test.conf").write_text(text)
        for f in ("shell.conf", "widgets.json", "desktop-icons.json"):   # his own settings (copies): as many widgets, tiles and pictures as at his login
            if (REAL / ".config/shelf" / f).exists():
                shutil.copy(REAL / ".config/shelf" / f, out / "config/shelf" / f)
        wp = REAL / ".cache/shelf/lock-wallpaper"
        if wp.exists() and not (cache / "shelf/lock-wallpaper").exists():
            (cache / "shelf").mkdir(exist_ok=True)
            shutil.copy(wp, cache / "shelf/lock-wallpaper")
        for d in ("fonts", "icons"):
            if (REAL / ".local/share" / d).is_dir():
                (out / "data" / d).symlink_to(REAL / ".local/share" / d)
        if (REAL / ".config/fontconfig").is_dir():
            shutil.copytree(REAL / ".config/fontconfig", out / "config/fontconfig")
        # as after the first login
        (out / "data/shelf/firstrun.done").touch()
        (out / "data/shelf/setup-assistant.done").touch()
        for f in (REAL / ".config/kdedefaults").glob("*"):
            shutil.copy(f, out / "config/kdedefaults" / f.name)
        (out / "config/kdedefaults/package").write_text("org.shelf.desktop")
        for name, text in (config or {}).items():
            (out / "config" / name).parent.mkdir(parents=True, exist_ok=True)
            (out / "config" / name).write_text(text)
        assets = os.environ.get("SHELF_ASSETS", str(REAL / ".local/share/shelf/apple-assets"))
        self.base = {"PATH": "/usr/local/bin:/usr/bin", "HOME": str(out / "home"), "USER": os.environ.get("USER", "user"), "LOGNAME": os.environ.get("USER", "user"), "SHELL": "/usr/bin/bash",
                     "XDG_RUNTIME_DIR": str(out / "run"), "XDG_CONFIG_HOME": str(out / "config"), "XDG_DATA_HOME": str(out / "data"), "XDG_CACHE_HOME": str(cache), "XDG_STATE_HOME": str(out / "state"), "SHELF_START_DIR": str(out / "state/shelf"),   # never /var/lib/shelf: the next real login
                     "LANG": "C.UTF-8", "DBUS_SYSTEM_BUS_ADDRESS": f"unix:path={out}/system-bus", "SHELF_AGENT_CLAUDE": "/nonexistent/claude", "SHELF_ASSETS": assets}
        self.login_env = {**self.base, "DBUS_SESSION_BUS_ADDRESS": f"unix:path={out}/run/bus", **(env or {})}
        self._system_bus(locale)
        script = out / "manager.sh"
        hide = "bwrap --dev-bind / / --tmpfs /dev/dri --tmpfs /tmp/.X11-unix --chmod 1777 /tmp/.X11-unix --die-with-parent " if os.environ.get("LOGIN_NO_GPU") else ""   # the processor draws
        script.write_text(f"#!/bin/sh\nexec {hide}env -i " + " ".join(f"'{k}={v}'" for k, v in self.base.items()) + " SYSTEMD_LOG_LEVEL=info /usr/lib/systemd/systemd --user --log-target=console\n")
        script.chmod(0o755)
        subprocess.run(["systemd-run", "--user", "-q", f"--unit={self.unit}", "-p", "Delegate=yes", "-p", "LimitCORE=1", "-p", "CPUWeight=10000", "-p", f"StandardOutput=file:{out}/manager.log",
                        "-p", f"StandardError=file:{out}/manager.log", "-p", "TimeoutStopSec=10", str(script)], check=True)
        self.until(lambda: "Startup finished" in self.read("manager.log"), 20)
        self.until(lambda: (out / "run/bus").exists(), 5)

    def _system_bus(self, locale):
        conf = self.out / "system-bus.conf"
        conf.write_text(f'<busconfig><type>session</type><listen>unix:path={self.out}/system-bus</listen><policy context="default"><allow send_destination="*" eavesdrop="true"/>'
                        '<allow eavesdrop="true"/><allow own="*"/></policy></busconfig>')
        self.procs.append(subprocess.Popen(["dbus-daemon", f"--config-file={conf}", "--nofork"], stderr=subprocess.DEVNULL))
        self.until(lambda: (self.out / "system-bus").exists(), 5)
        if locale:
            self.procs.append(subprocess.Popen([sys.executable, "-c", LOCALE, str(self.out / "locale-up")], env={**os.environ, "DBUS_SYSTEM_BUS_ADDRESS": self.base["DBUS_SYSTEM_BUS_ADDRESS"]}))
            self.until(lambda: (self.out / "locale-up").exists(), 10)

    def read(self, name):
        try:
            return (self.out / name).read_text(errors="replace")
        except OSError:
            return ""

    @staticmethod
    def until(what, secs):
        end = time.monotonic() + secs
        while time.monotonic() < end:
            if what():
                return True
            time.sleep(0.02)
        return False

    def ctl(self, *args):
        return subprocess.run(["systemctl", "--user", *args], env=self.login_env, capture_output=True, text=True, timeout=30).stdout

    def show(self, unit, *props):
        return dict(line.split("=", 1) for line in self.ctl("show", unit, "-p", ",".join(props)).splitlines() if "=" in line)

    def start(self, *args):
        self.t0 = time.clock_gettime(time.CLOCK_BOOTTIME)
        self.started = subprocess.Popen(["/usr/share/sddm/scripts/wayland-session", f"{self.prefix}/bin/startshelf", *args], env=self.login_env, start_new_session=True,
                                        stdout=(self.out / "startshelf.log").open("w"), stderr=subprocess.STDOUT)
        return self

    def drawn(self):
        # Only what the present shell drew: one that loses KWin just then still reports its frames, and is gone a moment later
        now = re.split(r"The Wayland connection broke|^killed the shell$", self.read("shell.log"), flags=re.M)[-1]
        return len(re.findall(r"startup: shelf-(?:desktop|menubar|dock) first frame", now)) >= 6

    def desktop(self, secs=30):
        """waits until all is drawn, with the wallpaper (older builds: until the splash is gone). Returns whether that came."""
        return self.until(lambda: self.drawn() and (" login: desktop" in self.read("shell.log") or self.read("splash-gone").endswith("\n")), secs)

    def phases(self) -> dict:
        r = {}

        def unit(label, u, prop):
            v = int(self.show(u, prop).get(prop, "0") or 0)
            if v:
                r[label] = v / 1e6 * 1000 - self.t0 * 1000
        unit("KWin started", "plasma-kwin_wayland.service", "ExecMainStartTimestampMonotonic")
        unit("shell started", "shelf-shell.service", "ExecMainStartTimestampMonotonic")
        unit("KDE core (kded) up", "plasma-core.target", "ActiveEnterTimestampMonotonic")
        for line in self.read("shell.log").splitlines():
            m = re.match(r"\s*(\d+\.\d+) startup: (.*)", line)
            if m:
                what = re.sub(r"shelf-(desktop|menubar|dock) first frame", r"\1 drawn", re.sub(r" \d+ ms.*", "", m[2]))
                r["shell: " + what] = float(m[1]) * 1000 - self.t0 * 1000   # the last screen counts
            elif m := re.match(r"\s*(\d+\.\d+) login: ", line):
                r["DESKTOP"] = float(m[1]) * 1000 - self.t0 * 1000
        if self.read("splash-gone") and "DESKTOP" not in r:   # up to r545
            r["DESKTOP"] = float(self.read("splash-gone")) * 1000 - self.t0 * 1000
        return r

    def close(self, politely=True):
        if not politely:   # measured, nothing left to see
            subprocess.run(["systemctl", "--user", "kill", "--signal=KILL", self.unit], capture_output=True)
            if self.started and self.started.poll() is None:
                os.killpg(self.started.pid, signal.SIGKILL)
        if self.started and self.started.poll() is None:
            self.started.terminate()
        subprocess.run(["systemctl", "--user", "stop", self.unit], capture_output=True)
        subprocess.run(["systemctl", "--user", "reset-failed", self.unit], capture_output=True)
        if self.started:
            try:
                self.started.wait(15)
            except subprocess.TimeoutExpired:
                os.killpg(self.started.pid, signal.SIGKILL)
        for p in self.procs:
            p.terminate()
            p.wait()


def compare(out, runs, specs):
    rows, builds, lost = {}, [], {}
    for s in specs:
        name, _, rest = s.partition("=")
        prefix, *env = rest.split(",")
        builds.append((name, Path(prefix).resolve(), dict(e.split("=", 1) for e in env)))
    sys.path.insert(0, str(Path(__file__).parent))
    import budgets
    for r in range(runs + 1):
        for name, prefix, env in builds:
            if r:
                budgets.quiet(int(os.environ.get("LOGIN_QUIET", "0")))
            x = Login(out / f"{name}-{r}", prefix, out / f"cache-{name}", env)
            try:
                ok = x.start().desktop()
                if r and not ok:
                    lost[name] = lost.get(name, 0) + 1
                elif r:
                    p = x.phases()
                    (x.out / "phases.json").write_text(json.dumps(p, indent=1))
                    for k, v in p.items():
                        if not k.startswith("_"):
                            rows.setdefault(k, {}).setdefault(name, []).append(v)
            finally:
                x.close(politely=False)
    names = [b[0] for b in builds]
    print(f"{'ms after the session script started':44}" + "".join(f"{n:>22}" for n in names))
    for k, by in sorted(rows.items(), key=lambda r: min(statistics.median(v) for v in r[1].values())):
        print(f"{k[:43]:44}" + "".join(f"{statistics.median(by[n]):7.0f} {min(by[n]):5.0f}-{max(by[n]):4.0f} ({len(by[n]):1})" if n in by else " " * 22 for n in names))
    for n, c in lost.items():
        print(f"!! {n}: {c} runs ended without a desktop")
    return 1 if lost else 0


# ------------------------------------------------------------------ does it always end in a desktop?
FIRST = "[Service]\nExecStart=\nExecStart=/bin/sh -c 'if [ ! -e {out}/tried ]; then touch {out}/tried; %s; fi; exec {kwin}'\n"
CASES = {
    "normal": {"early": True},
    "early KWin turned off": {"env": {"SHELF_EARLY_KWIN": "0"}, "early": False},
    "no keyboard service": {"locale": False, "early": False},
    "formats of another country": {"config": {"plasma-localerc": "[Formats]\nLANG=C.UTF-8\nLC_TIME=de_DE.UTF-8\n"}, "early": False},
    "another look chosen": {"config": {"kdeglobals": "[KDE]\nLookAndFeelPackage=org.kde.breezedark.desktop\n"}, "early": False},
    "variables of an earlier session": {"before": ("set-environment", "WAYLAND_DISPLAY=wayland-9", "DISPLAY=:77", "XAUTHORITY=/nonexistent"), "early": True},
    "KWin fails once": {"kwin": "exit 1", "early": False},
    "KWin hangs once": {"kwin": "sleep 1000", "early": False, "secs": 60},
    "KWin crashes at 0.2 s": {"kill": ("plasma-kwin_wayland.service", 0.2)},
    "KWin crashes at 0.6 s": {"kill": ("plasma-kwin_wayland.service", 0.6)},
    "KWin crashes at 1.2 s": {"kill": ("plasma-kwin_wayland.service", 1.2)},
    "the shell crashes at 0.3 s": {"kill": ("shelf-shell.service", 0.3)},
    "the shell crashes at 1 s": {"kill": ("shelf-shell.service", 1.0)},
    "KWin never works": {"kwin": "", "broken": True},
    "Safe Mode": {"args": ["--safe"], "env": {"SHELF_EARLY_KWIN": "1"}, "early": False, "safe": True},
    "ended after 0.2 s": {"end": 0.2},
    "ended after 0.5 s": {"end": 0.5},
    "ended after 1.5 s": {"end": 1.5},
}


BACK = {}


def case(out, prefix, name, c) -> str:
    kwin = "/usr/bin/kwin_wayland_wrapper --xwayland --virtual --no-lockscreen --width 1920 --height 1080 --output-count 2"
    if c.get("broken"):
        return never(out, prefix)
    drop = {"plasma-kwin_wayland.service": (FIRST % c["kwin"]).format(out=out, kwin=kwin)} if "kwin" in c else None
    x = Login(out, prefix, out.parent / "cache", c.get("env"), drop, c.get("locale", True), c.get("config"))

    def there(secs=40):
        """what is wrong with the desktop. It has to be there, drawn by the shell that runs now, for 3 s in a row: after a crash the
        shell is started again a second later"""
        begin = time.monotonic()
        end, since, was = begin + secs, None, None
        while time.monotonic() < end:
            u = x.show("shelf-shell.service", "ActiveState", "MainPID")
            here = u["MainPID"] if u.get("ActiveState") == "active" and x.drawn() else None
            if here is None or here != was:
                since, was = time.monotonic(), here
            elif time.monotonic() - since > 3:
                break
            time.sleep(0.05)
        else:
            return f"no desktop that stays ({u})"
        x.took = since - begin
        # up to r545 a logout was refused as long as the splash was up
        x.until(lambda: x.show("plasma-ksplash.service", "ActiveState")["ActiveState"] in ("inactive", "failed"), 35)
        if x.show("shelf-shell.service", "ActiveState")["ActiveState"] != "active":
            return "the shell is gone again"
        env = x.ctl("show-environment")
        m = re.search(r"^WAYLAND_DISPLAY=(\S+)$", env, re.M)
        if not m or not (out / "run" / m[1]).exists():
            return f"programs started now find no display ({m and m[1]})"
        if not re.search(r"^DISPLAY=:\d+$", env, re.M) or "XAUTHORITY=" not in env:
            return "X11 programs find no display"
        p = subprocess.run(["systemd-run", "--user", "-q", "--wait", "--pipe", "-p", "RuntimeMaxSec=10", "kscreen-doctor", "-o"], env=x.login_env, capture_output=True, text=True, timeout=30)
        return "" if p.stdout.count("Output:") == 2 else f"KWin doesn't answer programs: {p.stdout[-200:]}{p.stderr[-200:]}"

    def over():
        """what is wrong after the login has ended"""
        try:
            x.started.wait(40)
        except subprocess.TimeoutExpired:
            return "startshelf is still there"
        if not x.until(lambda: x.show("plasma-kwin_wayland.service", "ActiveState")["ActiveState"] in ("inactive", "failed"), 20):
            return "KWin is still there"
        left = [v for v in ("SHELF_SESSION", "WAYLAND_DISPLAY", "DISPLAY", "PLASMA_DEFAULT_SHELL", "KDE_FULL_SESSION") if re.search(rf"^{v}=", x.ctl("show-environment"), re.M)]
        return f"left behind for the next session: {', '.join(left)}" if left else ""
    try:
        if "before" in c:
            x.ctl(*c["before"])
        x.start(*c.get("args", []))
        if "end" in c:
            time.sleep(c["end"])
            x.started.terminate()
        else:
            if "kill" in c:
                unit, at = c["kill"]
                x.until(lambda: x.show(unit, "MainPID")["MainPID"] != "0", 20)
                time.sleep(at)
                pid = x.show(unit, "MainPID")["MainPID"]
                if unit != "shelf-shell.service":   # KWin itself: its wrapper starts it again
                    pid = Path(f"/proc/{pid}/task/{pid}/children").read_text().split()[0]
                os.kill(int(pid), signal.SIGKILL)
                (out / "shell.log").open("a").write("killed the shell\n" if unit == "shelf-shell.service" else "killed KWin\n")
            wrong = there(c.get("secs", 40))
            if wrong:
                return wrong
            BACK[name] = x.took
            before_plasma = "KWin first" in x.read("startshelf.log")
            if "early" in c and before_plasma != c["early"]:
                return f"KWin was {'' if before_plasma else 'not '}started before Plasma"
            glass = subprocess.run(["gdbus", "introspect", "--session", "--dest", "org.kde.KWin", "--object-path", "/ShelfGlass"], env=x.login_env, capture_output=True, text=True, timeout=20).stdout
            if ("org.shelf.Glass" in glass) == bool(c.get("safe")):
                return f"glass is {'on' if c.get('safe') else 'missing'}"
        if "end" not in c and not x.until(lambda: not list((out / "state/shelf").glob(os.environ.get("USER", "user"))), 10):
            return "the desktop is there, but the next login would take this one for a failure"
        if "end" not in c:
            subprocess.run(["gdbus", "call", "--session", "--timeout", "10", "--dest", "org.kde.Shutdown", "--object-path", "/Shutdown", "--method", "org.kde.Shutdown.logout"], env=x.login_env, capture_output=True, timeout=20)
        wrong = over()
        if wrong:
            return "after the logout: " + wrong
        # the user manager goes on (lingering), and the next login finds what this one left
        for f in ("shell.log", "kwin.log"):
            (out / f).rename(out / f"first-{f}") if (out / f).exists() else None
        x.start()
        wrong = there()
        return "the next login: " + wrong if wrong else ""
    finally:
        x.close()


def never(out, prefix) -> str:
    """a KWin that ends at once, always: every login comes back to the login screen, says why, and the third is Safe Mode"""
    drop = {"plasma-kwin_wayland.service": "[Service]\nExecStart=\nExecStart=/bin/sh -c 'env > {out}/kwin-env; exit 1'\n".format(out=out)}
    x = Login(out, prefix, out.parent / "cache", None, drop)
    try:
        for n in (1, 2, 3):
            x.start()
            try:
                x.started.wait(60)
            except subprocess.TimeoutExpired:
                return f"login {n} ends in nothing: startshelf is still there after a minute"
            report = x.read("state/shelf/last-failed-start.txt")
            if "KWin, which draws the windows" not in report and "before the desktop was there" not in report:
                return f"login {n} doesn't say why: {report[:200]!r}"
            if ("SHELF_SAFE_MODE=1" in x.read("kwin-env")) != (n == 3):
                return f"login {n}: Safe Mode is {'missing' if n == 3 else 'on'}"
            left = x.ctl("show-environment")
            if "SHELF_S" in left:
                return "left behind for the next session: SHELF_*"
        return ""
    finally:
        x.close()


def cases(out, prefix, only=()) -> int:
    bad = 0
    # "KWin crashes at 1.35 s", "the shell crashes at 2 s": any moment can be asked for
    for name in only:
        m = re.fullmatch(r"(KWin|the shell) crashes at ([\d.]+) s", name)
        if m and name not in CASES:
            CASES[name] = {"kill": ("plasma-kwin_wayland.service" if m[1] == "KWin" else "shelf-shell.service", float(m[2]))}
    for name, c in CASES.items():
        if only and name not in only:
            continue
        wrong = case(out / re.sub(r"\W+", "-", name), prefix, name, c)
        if "kill" in c and name in BACK:
            print(f"     desktop back {BACK[name]:.1f} s after the crash", flush=True)
        bad += bool(wrong)
        print(f"{'FAIL' if wrong else 'ok  '} {name}{': ' + wrong if wrong else ''}", flush=True)
    print(f"RESULT {'FAILED' if bad else 'ok'}")
    return 1 if bad else 0


if __name__ == "__main__":
    folder = Path(sys.argv[1]).resolve()
    if sys.argv[2] == "cases":
        sys.exit(cases(folder, Path(sys.argv[3]).resolve(), sys.argv[4:]))
    sys.exit(compare(folder, int(sys.argv[2]), sys.argv[3:]))
