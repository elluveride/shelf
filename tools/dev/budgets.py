#!/usr/bin/env python3
"""The parts of budgets.sh (see there): budgets.py nested|live|jarvis <result.json>, quiet <seconds>, table <dir>."""
import json
import os
import re
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
# a 1920x1080 screen at 240 Hz (kscreen-doctor -o); another one: BUDGET_MHZ=180000 BUDGET_SIZE=1920x1080. BUDGET_ONLY="mc cc": only these
MHZ = int(os.environ.get("BUDGET_MHZ", "239760"))
SIZE = tuple(int(v) for v in os.environ.get("BUDGET_SIZE", "1920x1080").split("x"))
FRAME = 1e6 / MHZ   # ms
# surface -> what it does; each opened and closed on its own, ten windows behind it
SURFACES = {"cc": "Control Center", "ccexpand": "Control Center tile opening up", "nc": "Notification Center", "switcher": "Cmd+Tab",
            "stack": "Dock stack", "banner": "Banner", "zoom": "Window zoom", "fullscreen": "Full screen", "menubar": "Menu bar over full screen"}
# key -> (what, budget, unit, where it is measured)
BUDGETS = {
    "dock_frame": ("Frame time, 10 windows, Dock magnification (p95)", FRAME, "ms", "nested"),
    "dock_dropped": ("  dropped frames", 0.0, "%", "nested"),
    "mc_frame": ("Frame time, 10 windows, Mission Control (p95)", FRAME, "ms", "nested"),
    "mc_dropped": ("  dropped frames, once it moves", 0.0, "%", "nested"),
    "mc_first": ("  first frame: view built, nothing moves yet", None, "ms", "nested"),
    "spaces_frame": ("Frame time, 10 windows, Spaces (p95)", FRAME, "ms", "nested"),
    "spaces_dropped": ("  dropped frames", 0.0, "%", "nested"),
    **{f"{k}_{what}": (f"Frame time, 10 windows, {v} (p95)", FRAME, "ms", "nested") if what == "frame" else ("  dropped frames", 0.0, "%", "nested")
       for k, v in SURFACES.items() for what in ("frame", "dropped")},
    "glass": ("Glass, GPU time per frame (worst surface)", 1.5, "ms", "nested"),
    "shell_mem": ("shelf-shell idle memory (PSS)", 250, "MB", "nested"),
    "shell_cpu": ("shelf-shell idle CPU", 1.0, "%", "nested"),
    "spotlight": ("Spotlight on screen after Cmd+Space (median)", 80, "ms", "nested"),
    "shell_mem_live": ("shelf-shell memory in use (PSS)", 250, "MB", "live"),
    "shell_cpu_live": ("shelf-shell CPU over the whole session", 1.0, "%", "live"),
    "session_mem": ("Whole Shelf session (PSS)", 1434, "MB", "live"),
    "login": ("Login to usable desktop (median)", 3.0, "s", "live"),
    "fastpath": ("Jarvis fast path, answer", 300, "ms", "mock"),
    "first_word": ("Jarvis first word, own share", 1500, "ms", "mock"),
}


def pct(values, p):
    s = sorted(values)
    return s[min(len(s) - 1, int(len(s) * p))]


def frames(stats: dict, first=0) -> dict:
    """{p95, dropped %, frames} of the busiest output. KWin draws only when something changes: a gap over 100 ms is a pause. A frame
    is dropped when it comes more than half a refresh late. first=1 leaves out the first interval."""
    best = max(stats["outputs"], key=lambda o: o["frames"])
    period = 1000 / best["refreshHz"]
    busy = [d for d in best["intervalsMs"][first:] if d <= 100]
    if len(busy) < 50:
        return {}
    return {"p95": pct(busy, 0.95), "median": statistics.median(busy), "max": max(busy), "frames": len(busy), "refreshHz": best["refreshHz"],
            "dropped": 100 * sum(round(d / period) - 1 for d in busy if d > 1.5 * period) / len(busy)}


def pss(pid) -> int:
    """kB. KWin may raise its priority, so the kernel keeps its Pss from other programs: its Rss counts then, which is too high
    rather than too low (code shared with other programs counts in full). 0 if the process is gone."""
    for f, key in (("smaps_rollup", "Pss"), ("status", "VmRSS")):
        try:
            return int(re.search(rf"^{key}:\s+(\d+)", Path(f"/proc/{pid}/{f}").read_text(), re.M)[1])
        except (OSError, TypeError):
            pass
    return 0


def rss(pid) -> int:
    return int(re.search(r"^VmRSS:\s+(\d+)", Path(f"/proc/{pid}/status").read_text(), re.M)[1])


def cpu(pid) -> float:
    f = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")


# ------------------------------------------------------------------ live (reads only)
# What a Shelf session starts by itself. Everything in session.slice and background.slice belongs to it, and the daemons that sit in
# app.slice; apps, and what other programs brought along, don't.
APP_SLICE = re.compile(r"^(shelf-agent|dconf|dbus-.*(kded|kglobalaccel|KSplash|atspi|kwalletd|ksecretd|shelf|kactivitymanager)|app-org\.kde\.\w+@autostart|gvfs-.*|plasma-.*|xdg-.*)")


def belongs(cgroup: str) -> bool:
    if re.search(r"/session-\w+\.scope$", cgroup):   # startplasma and the login itself
        return True
    m = re.search(r"/user@\d+\.service/(session|background|app)\.slice/(.*)$", cgroup)
    if not m:
        return False
    return m[1] != "app" or bool(APP_SLICE.match(m[2].split("/")[-1]))


def live(out):
    rows = []
    for d in Path("/proc").glob("[0-9]*"):
        try:
            if d.stat().st_uid == os.getuid() and belongs((d / "cgroup").read_text().strip()):
                rows.append((pss(d.name), (d / "comm").read_text().strip(), int(d.name)))
        except OSError:
            pass
    rows.sort(reverse=True)
    r = {"session_mem": sum(m for m, _, _ in rows) / 1024, "session_processes": [[c, round(m / 1024, 1)] for m, c, _ in rows]}
    for m, name, pid in rows:
        if name == "shelf-shell":
            up = time.clock_gettime(time.CLOCK_BOOTTIME) - int(Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19]) / os.sysconf("SC_CLK_TCK")
            r |= {"shell_mem_live": m / 1024, "shell_rss_live": rss(pid) / 1024, "shell_cpu_live": 100 * cpu(pid) / up, "shell_up_h": up / 3600}
    entries = journal()
    r["logins"], r["login_phases"] = logins(entries), login_phases(entries)
    if r["logins"]:
        r["login"] = statistics.median(s for _, s in r["logins"][-5:])
    Path(out).write_text(json.dumps(r, indent=1))


def journal() -> list[dict]:
    p = subprocess.run(["journalctl", "-o", "json", "--no-pager", "--since", "-30 days", "--output-fields=MESSAGE,SYSLOG_IDENTIFIER,USER_UNIT,_COMM",
                        "SYSLOG_IDENTIFIER=sddm", "+", "SYSLOG_IDENTIFIER=sddm-helper", "+", "USER_UNIT=plasma-ksplash.service", "+", "USER_UNIT=plasma-kwin_wayland.service",
                        "+", "USER_UNIT=shelf-shell.service", "+", "_SYSTEMD_USER_UNIT=plasma-kwin_wayland.service", "+", "_SYSTEMD_USER_UNIT=shelf-shell.service", "PRIORITY=6"], capture_output=True, text=True)
    return [json.loads(line) for line in p.stdout.splitlines()]


# where a login is, by what the journal says
PHASES = (("session", "sddm-helper", "Starting Wayland user session"), ("KWin", "systemd", "Starting KDE Wayland Compositor"), ("shell", "systemd", "Started Shelf shell"),
          ("KWin's display", "kwin_wayland", "No backend specified, automatically choosing drm"), ("outputs", "kwin_wayland", "drmSetClientCap|Using legacy mode|Atomic Mode Setting"))


def login_phases(entries) -> list[dict]:
    """[{at: date, total: s, phases: {name: ms after the password}}]. The password: sddm gets it from the greeter. The end: the shell's own line
    (loginlog.h: desktop, menu bar, Dock and wallpaper on every display), which also brings its phases; up to r545 the end of the splash,
    which came about 0.1 s after the same moment. A splash that ended by its 30 s limit is no login time."""
    r, start, seen = [], None, {}

    def done(t):
        nonlocal start
        if t - start < 25:
            r.append({"at": time.strftime("%Y-%m-%d %H:%M", time.localtime(start)), "total": round(t - start, 2), "phases": {**seen, "desktop": round((t - start) * 1000)}})
        start = None
    for e in entries:
        t, msg, who = int(e["__REALTIME_TIMESTAMP"]) / 1e6, str(e.get("MESSAGE", "")), e.get("SYSLOG_IDENTIFIER", "")
        if who == "sddm" and "greeter: Login" in msg:
            start, seen = t, {}
        if not start:
            continue
        for name, ident, pattern in PHASES:
            if name not in seen and who == ident and re.search(pattern, msg):
                seen[name] = round((t - start) * 1000)
        m = re.match(r"login: desktop after (\d+) ms \((.*)\)$", msg)
        if m:
            began = t - int(m[1]) / 1000   # startshelf
            seen["startshelf"] = round((began - start) * 1000)
            for part in m[2].split(", "):
                name, _, ms = part.rpartition(" ")
                seen[name] = round((began - start) * 1000) + int(ms)
            seen.pop("shell", None)   # "shell started", from the shell itself
            done(t)
        elif e.get("USER_UNIT") == "plasma-ksplash.service" and re.search(r"Finished|Stopped|Consumed", msg) and "skipped" not in msg:
            done(t)
    return r


def logins(entries) -> list:
    """[date, seconds]"""
    return [[p["at"], p["total"]] for p in login_phases(entries)]


def login_text(phases: list[dict]) -> str:
    """the last logins, a line each: what was there how many ms after the password"""
    return "\n".join(f"  {p['at']}  {p['total']:.2f} s: " + ", ".join(f"{k} {v}" for k, v in sorted(p["phases"].items(), key=lambda x: x[1])) for p in phases[-5:])


# ------------------------------------------------------------------ jarvis (mock)
def jarvis(out):
    import helpers
    from mock_api import MockApi

    def ask(text, script, n=9):
        first, spent = [], []
        with MockApi(script=[dict(t) for _ in range(n + 1) for t in script]) as api:
            eng, sink, _ex, timeline = helpers.make_engine(api.base_url)

            async def go():
                for _ in range(n + 1):
                    del timeline[:]
                    sink.done_event.clear()
                    marks, plain = [], sink.delta
                    sink.delta = lambda c, t: (marks.append(time.perf_counter()), plain(c, t))
                    t0 = time.perf_counter()
                    await eng.ask("", text)
                    await sink.done_event.wait()
                    sink.delta = plain
                    spent.append((time.perf_counter() - t0) * 1000)
                    first.append((marks[0] - t0) * 1000 if marks else spent[-1])
            helpers.run(go())
            used = len(api.requests)
        helpers.cleanup_all()
        return statistics.median(first[1:]), statistics.median(spent[1:]), used
    fast = ask("set a timer for 5 minutes", [{"text": "unused"}])
    word = ask("why is the sky blue", [{"text": "Because blue light scatters more. That is all."}])
    assert fast[2] == 0, "the fast path asked the model"
    Path(out).write_text(json.dumps({"fastpath": fast[1], "first_word": word[0]}, indent=1))


# ------------------------------------------------------------------ nested (inside kwin-shot.sh)
def nested(out):
    import dbus
    import dbus.mainloop.glib
    import dbus.service
    from gi.repository import GLib
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    sys.path.insert(0, str(HERE))
    import uidrive as ui
    bus = dbus.SessionBus()
    kwin = lambda path, i: dbus.Interface(bus.get_object("org.kde.KWin", path), i)  # noqa: E731
    fr, glass = kwin("/ShelfFrames", "org.shelf.Frames"), kwin("/ShelfGlass", "org.shelf.Glass")
    shell_pid = int(bus.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID("org.shelf.Shell", dbus_interface="org.freedesktop.DBus"))
    W, H = SIZE
    r = {}

    def save():
        Path(out).write_text(json.dumps(r, indent=1))

    subprocess.run(f"kscreen-doctor output.1.addCustomMode.{W}.{H}.{MHZ}.reduced; sleep 1; kscreen-doctor output.1.mode.2", shell=True, stdout=subprocess.DEVNULL)
    # idle first: nothing opened, no windows, as after a login
    time.sleep(5 if os.environ.get("BUDGET_ONLY") else 25)
    a, t0 = cpu(shell_pid), time.monotonic()
    time.sleep(2 if os.environ.get("BUDGET_ONLY") else 40)
    r["shell_cpu"] = 100 * (cpu(shell_pid) - a) / (time.monotonic() - t0)
    r["shell_mem"], r["shell_rss"] = pss(shell_pid) / 1024, rss(shell_pid) / 1024
    save()
    # ten windows with something in them
    qml = Path(out).with_suffix(".qml")
    qml.write_text("import QtQuick\nimport QtQuick.Window\nItem { Repeater { model: 10; Item { required property int index; Window { visible: true; width: 900; height: 620;"
                   " title: 'budget ' + index; color: Qt.hsla(index / 10, 0.45, 0.6, 1); Grid { anchors.fill: parent; anchors.margins: 40; columns: 12; spacing: 12;"
                   " Repeater { model: 96; Text { required property int index; text: 'Shelf ' + index; font.pixelSize: 15 } } } } } } }\n")
    apps = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(qml)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(5)
    n = ui.kwin_js("let n = 0; for (const w of workspace.windowList()) if (w.caption.startsWith('budget')) "
                   "{ w.frameGeometry = {x: 60 + (n % 5) * 380, y: 60 + Math.floor(n / 5) * 520 + (n % 5) * 25, width: 900, height: 620}; ++n } print(n)")
    assert n.splitlines()[-1].strip().endswith("10"), f"windows: {n}"
    ui.hold_pointer()
    time.sleep(2)

    def timed(name, act, rounds=7):
        """The median of the rounds counts: one round in which another program had the graphics card says nothing about Shelf."""
        if os.environ.get("BUDGET_ONLY") and name not in os.environ["BUDGET_ONLY"].split():
            return
        act()   # once unmeasured: shaders and textures are made on first use
        time.sleep(1.5)
        glass.ResetStats()
        got = []
        for _ in range(rounds):
            fr.Start()
            act()
            raw = json.loads(str(fr.Stop()))
            r.setdefault("counts", {}).setdefault(name, []).append([o["frames"] for o in raw["outputs"]])
            f = frames(raw, first=name == "mc")   # Mission Control builds its view in the first frame and moves after it
            if f:
                iv = max(raw["outputs"], key=lambda o: o["frames"])["intervalsMs"]
                got.append(f | {"gapsAt": [(i, round(d, 1)) for i, d in enumerate(iv) if d > 1.5 * FRAME]})
            time.sleep(0.5)
        r[f"{name}_rounds"], r[f"{name}_glassGpuMs"] = got, json.loads(str(glass.Stats())).get("gpuMsPerFrame")
        if got:
            r[f"{name}_frame"], r[f"{name}_dropped"] = (statistics.median(f[k] for f in got) for k in ("p95", "dropped"))
            r[f"{name}_dropped_best"] = min(f["dropped"] for f in got)
            if name == "mc":
                r["mc_first"] = statistics.median(f["gapsAt"][0][1] if f["gapsAt"] and f["gapsAt"][0][0] == 0 else FRAME for f in got)
        save()

    def sweep():
        cmd = []
        for x in [*range(W // 2 - 420, W // 2 + 420, 7), *range(W // 2 + 420, W // 2 - 420, -7)]:
            cmd += ["move", x, H - 40, "wait", 5]
        ui.pointer(*cmd, "move", W // 2, H // 2)

    accel = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/component/kwin"), "org.kde.kglobalaccel.Component")

    def mission_control():
        accel.invokeShortcut("Shelf Mission Control")
        time.sleep(0.9)
        accel.invokeShortcut("Shelf Mission Control")
        time.sleep(0.9)

    desks = kwin("/VirtualDesktopManager", "org.kde.KWin.VirtualDesktopManager")

    def spaces():
        for s in ("Switch One Desktop to the Right", "Switch One Desktop to the Left"):
            accel.invokeShortcut(s)
            time.sleep(0.9)
    timed("dock", sweep)
    timed("mc", mission_control)
    desks.createDesktop(1, "Desktop 2")
    time.sleep(0.5)
    timed("spaces", spaces)
    sh = dbus.Interface(bus.get_object("org.shelf.Shell", "/Shell"), "org.shelf.Shell")
    notes = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications"), "org.freedesktop.Notifications")

    def window(code):
        """a KWin script loaded beforehand: loading one takes too long to be part of what is timed"""
        path = Path(out).with_suffix(f".{len(code)}.js")
        path.write_text("const w = workspace.windowList().find(w => w.caption == 'budget 9'); if (w) { workspace.activeWindow = w; %s }" % code)

        def run():
            i = kwin("/Scripting", "org.kde.kwin.Scripting").loadScript(str(path), f"b{time.monotonic_ns()}", signature="ss")
            kwin(f"/Scripting/Script{i}", "org.kde.kwin.Script").run()
        return run
    zoom, unzoom = window("w.setMaximize(true, true);"), window("w.setMaximize(false, false);")
    whole, part = window("w.fullScreen = true;"), window("w.fullScreen = false;")

    def twice(there, back, pause, times=2):
        """there and back several times: one alone has too few frames for a p95 (frames() wants 50)"""
        def act():
            for _ in range(times):
                there()
                time.sleep(pause)
                back()
                time.sleep(pause)
        return act

    def banner():
        i = notes.Notify("Budget", dbus.UInt32(0), "", "Budget", "A banner", dbus.Array([], "s"), dbus.Dictionary({}, "sv"), 0)
        time.sleep(0.7)
        notes.CloseNotification(i)
        time.sleep(0.6)
    timed("cc", twice(sh.ToggleControlCenter, sh.ToggleControlCenter, 0.6))
    timed("nc", twice(sh.ToggleNotificationCenter, sh.ToggleNotificationCenter, 0.7))
    import shutil   # Cmd+Tab shows nothing with one app only: a second one, by another name
    other = Path(out).with_name("budgetother")
    shutil.copy("/usr/lib/qt6/bin/qml", other)
    two = Path(out).with_suffix(".two.qml")
    two.write_text("import QtQuick\nimport QtQuick.Window\nWindow { visible: true; width: 300; height: 200; title: 'second' }\n")
    second = subprocess.Popen([str(other), str(two)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2)

    def cmd_tab():   # the panel stands only while Cmd is really down; letting go commits and it fades
        for _ in range(4):
            p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "keydown", "125", "wait", "500", "keyup", "125"])
            time.sleep(0.08)
            sh.SwitcherNext()
            p.wait()
            time.sleep(0.5)
    timed("switcher", cmd_tab)
    second.terminate()
    time.sleep(0.8)
    timed("stack", twice(lambda: sh.OpenStack("downloads"), sh.CloseAll, 0.6))
    timed("banner", lambda: [banner() for _ in range(2)])
    timed("zoom", twice(zoom, unzoom, 0.5))
    timed("fullscreen", twice(whole, part, 1.0, 1))
    whole()
    time.sleep(1.2)
    timed("menubar", twice(lambda: ui.pointer("move", W // 2, 0), lambda: ui.pointer("move", W // 2, H // 2), 0.8))
    part()
    time.sleep(1.2)
    sh.ToggleControlCenter()
    time.sleep(0.8)
    ui.move(W - 210, 75)      # the Wi-Fi tile
    timed("ccexpand", twice(lambda: ui.pointer("click"), lambda: ui.pointer("key", 1), 0.6))
    sh.CloseAll()
    time.sleep(0.6)
    # Spotlight: from the Space key of a real Cmd+Space to KWin showing its window, plus the one refresh until it is on the screen.
    # The first opening, which builds the panel, is listed but doesn't count.
    mapped = []

    class Perf(dbus.service.Object):
        @dbus.service.method("org.shelf.Perf", in_signature="s")
        def Added(self, name):
            mapped.append((time.clock_gettime(time.CLOCK_MONOTONIC) * 1000, str(name)))
    perf = Perf(bus, "/Perf")   # noqa: F841 (has to stay)
    js = Path(out).with_suffix(".js")
    js.write_text(f'workspace.windowAdded.connect((w) => callDBus("{bus.get_unique_name()}", "/Perf", "org.shelf.Perf", "Added", String(w.resourceName)));')
    n = kwin("/Scripting", "org.kde.kwin.Scripting").loadScript(str(js), "budgets", signature="ss")
    kwin(f"/Scripting/Script{n}", "org.kde.kwin.Script").run()
    ctx, times = GLib.MainContext.default(), []

    def spin(secs):
        end = time.monotonic() + secs
        while time.monotonic() < end:
            if not ctx.iteration(False):
                time.sleep(0.0005)
    for _ in range(10):
        del mapped[:]
        p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", "keydown", "125", "wait", "120", "stamp", "key", "57", "wait", "60", "keyup", "125"], stdout=subprocess.PIPE, text=True)
        spin(1.2)
        pressed = float(p.communicate()[0])
        hit = [t for t, name in mapped if name == "shelf-shell" and t >= pressed]
        if hit:
            times.append(hit[0] - pressed + FRAME)
        sh.CloseAll()
        spin(0.8)
    assert len(times) > 5, f"Cmd+Space opened nothing: {times}"
    r["spotlight_times"], r["spotlight"] = times, statistics.median(times[1:])
    save()
    apps.terminate()


def quiet(limit):
    end = time.monotonic() + limit
    while True:
        a = [int(x) for x in Path("/proc/stat").read_text().split("\n")[0].split()[1:]]
        time.sleep(5)
        b = [int(x) for x in Path("/proc/stat").read_text().split("\n")[0].split()[1:]]
        idle = (b[3] + b[4] - a[3] - a[4]) / max(1, sum(b[:8]) - sum(a[:8]))
        if idle > 0.75:
            return 0
        if time.monotonic() > end:
            return 1


def table(folder) -> int:
    got = {}
    for p in Path(folder).glob("part-*.json"):
        got |= json.loads(p.read_text())
    try:   # glass-bench.sh: something that moves on the whole screen behind one surface, so its glass is blurred anew every frame
        bench = {k: v.get("gpuMsPerFrame") for k, v in json.loads(Path(folder, "glass/results.json").read_text()).items()}
        got["glass_surfaces"] = bench
        got["glass"] = max(v for v in bench.values() if v is not None)
    except (OSError, ValueError, AttributeError):
        pass
    bad, rows = 0, []
    for key, (what, budget, unit, where) in BUDGETS.items():
        v = got.get(key)
        ok = None if v is None or budget is None else v <= budget + 0.05   # the clock's own scatter around a refresh
        bad += ok is False
        rows.append((what, "" if budget is None else f"{round(budget, 2):g} {unit}", "not measured" if v is None else f"{v:.2f} {unit}" if v < 10 else f"{v:.0f} {unit}",
                     where, {None: "-", True: "pass", False: "FAIL"}[ok]))
    print(f"{'':52s} {'budget':>9s}  {'measured':>12s}  where")
    for w, b, v, where, ok in rows:
        print(f"{w:52s} {b:>9s}  {v:>12s}  {where:7s} {ok}")
    if got.get("login_phases"):
        print("\nLogins, ms after the password:\n" + login_text(got["login_phases"]))
    Path(folder, "budgets.json").write_text(json.dumps({"rows": rows, **got}, indent=1))
    return 1 if bad else 0


if __name__ == "__main__":
    cmd, arg = sys.argv[1:3]
    sys.exit({"nested": nested, "live": live, "jarvis": jarvis, "quiet": lambda s: quiet(int(s)), "table": table}[cmd](arg) or 0)
