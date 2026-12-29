#!/usr/bin/env python3
"""Driver of shell-perf.sh: runs inside the nested session, talks to shelf-shell over D-Bus (org.shelf.ShellDev)."""
import collections, json, os, re, statistics, subprocess, sys, time
import gi
from gi.repository import Gio, GLib

PID, OUT, MODES = int(sys.argv[1]), sys.argv[2], sys.argv[3:] or ["idle", "open"]
IDLE_S = int(os.environ.get("PERF_IDLE_S", "60"))
# what to open -> the title of the surface that must appear
PANELS = {"spotlight": "shelf-spotlight", "spotlight:cal": "shelf-spotlight", "cc": "shelf-cc", "cc:sound": "shelf-cc",
          "nc": "shelf-nc", "apps": "shelf-apps", "menu:apple": "shelf-dropdown", "menu:File": "shelf-dropdown",
          "stack:downloads": "shelf-stack", "hud": "shelf-hud", "write:Hello": "shelf-write",
          "widgets-edit": "shelf-wgallery", "widgets-config:weather": "shelf-weditor", "forcequit": "shelf-session",
          "about:org.shelf.finder": "About", "empty-trash": "shelf-session", "select": "shelf-screenshot", "notify": "shelf-banner"}
LIGHT = ["menu:apple", "spotlight", "cc"]
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
loop = GLib.MainContext.default()
seen = []   # (monotonic time, title) of every window KWin added


def call(dest, path, iface, method, sig=None, *args, timeout=20000):
    return bus.call_sync(dest, path, iface, method, GLib.Variant(sig, args) if sig else None, None, 0, timeout, None)


def dev(method, *args):
    return call("org.shelf.Shell", "/Dev", "org.shelf.ShellDev", method, "(s)" if args else None, *args)


def spin(secs, until=lambda: False):
    end = time.monotonic() + secs
    while time.monotonic() < end and not until():
        if not loop.iteration(False):
            time.sleep(0.0005)


def watch_windows():
    xml = '<node><interface name="org.shelf.Perf"><method name="Added"><arg type="s" direction="in"/></method></interface></node>'
    def on_call(_c, _s, _p, _i, _m, params, inv):
        seen.append((time.monotonic(), params.unpack()[0]))
        inv.return_value(None)
    bus.register_object("/Perf", Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0], on_call, None, None)
    js = f"{OUT}/watch.js"
    open(js, "w").write('workspace.windowAdded.connect((w) => callDBus("%s", "/Perf", "org.shelf.Perf", "Added", String(w.resourceName) + "|" + String(w.caption)));'
                        % bus.get_unique_name())
    n = call("org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", "loadScript", "(ss)", js, "perf").unpack()[0]
    call("org.kde.KWin", f"/Scripting/Script{n}", "org.kde.kwin.Script", "run")


GROUPS = [("brk heap", lambda n: n == "[heap]"), ("anon", lambda n: n.startswith("[anon") or n == ""), ("QML/JS heap", lambda n: "QtQml" in n),
          ("GPU driver", lambda n: "gallium" in n or "LLVM" in n or "vulkan" in n or "/dev/dri" in n or "libdrm" in n),
          ("fonts", lambda n: n.endswith((".otf", ".ttf", ".ttc", ".woff2", ".pfb"))),
          ("shelf code", lambda n: "shelf" in n), ("Qt/KDE code", lambda n: "Qt6" in n or "KF6" in n or "/qt6/" in n)]


def memory(tag=None):
    if tag and "PROF_OUT=" in os.environ.get("PERF_SHELL_ENV", ""):   # a heap profiler is preloaded: it writes a dump per snapshot
        os.kill(PID, 12)
        spin(4)
    if tag:   # kept for smaps-diff.py
        open(f"{OUT}/smaps-{tag}", "w").write(open(f"/proc/{PID}/smaps").read())
    names = collections.Counter(n for n, _, _ in tasks().values())
    roll = {k: int(v) for k, v in re.findall(r"^(\w+):\s+(\d+) kB", open(f"/proc/{PID}/smaps_rollup").read(), re.M)}
    by, cur = collections.Counter(), "other"
    for line in open(f"/proc/{PID}/smaps"):
        m = re.match(r"^[0-9a-f]+-[0-9a-f]+ \S+ \S+ \S+ \d+\s*(.*)$", line)
        if m:
            cur = next((g for g, f in GROUPS if f(m[1])), "other")
        elif line.startswith("Pss:"):
            by[cur] += int(line.split()[1])
    gpu, done = 0, set()   # one DRM client can sit behind several fds
    for f in os.listdir(f"/proc/{PID}/fdinfo"):
        try:
            t = open(f"/proc/{PID}/fdinfo/{f}").read()
        except OSError:
            continue
        c = re.search(r"drm-client-id:\s+(\d+)", t)
        if c and c[1] not in done:
            done.add(c[1])
            gpu += sum(int(v) * {"": 1 / 1024, "KiB": 1, "MiB": 1024}[u or ""] for v, u in
                       re.findall(r"drm-total-\w+:\s+(\d+)(?: (KiB|MiB))?", t))
    threads = len(os.listdir(f"/proc/{PID}/task"))
    st = json.loads(dev("Stats").unpack()[0])
    mb = lambda kb: round(kb / 1024, 1)
    return {"rss": mb(roll["Rss"]), "pss": mb(roll["Pss"]), "private_dirty": mb(roll["Private_Dirty"]), "swapped": mb(roll["Swap"]),
            "anon_huge": mb(roll["AnonHugePages"]), "shared_clean": mb(roll["Shared_Clean"]), "gpu": mb(gpu), "threads": threads,
            "render_threads": names["QSGRenderThread"], "gl_contexts": names["shelf-sh:gdrv0"], "glthreads": names["shelf-shel:gl0"],
            "malloc_used": mb((st["used"] + st["mmapped"]) / 1024), "malloc_free": mb(st["free"] / 1024),
            "fds": len(os.listdir(f"/proc/{PID}/fd")), "windows": st["windows"], "items": st["items"], "objects": st["objects"], **{f"pss {k}": mb(v) for k, v in by.items()}}


def tasks():
    r = {}
    for t in os.listdir(f"/proc/{PID}/task"):
        try:
            s = open(f"/proc/{PID}/task/{t}/status").read()
            r[t] = (open(f"/proc/{PID}/task/{t}/comm").read().strip(), int(re.search(r"^voluntary_ctxt_switches:\s+(\d+)", s, re.M)[1]),
                    int(open(f"/proc/{PID}/task/{t}/schedstat").read().split()[0]))
        except OSError:
            pass
    return r


def wakeups(secs):
    a, t0, kids = tasks(), time.monotonic(), set()
    while time.monotonic() - t0 < secs:
        kids |= set(open(f"/proc/{PID}/task/{PID}/children").read().split())
        spin(0.02)
    b, dt, by = tasks(), time.monotonic() - t0, collections.Counter()
    cpu = 0
    for t, (name, v, c) in b.items():
        o = a.get(t, (name, 0, 0))
        by[name] += v - o[1]
        cpu += c - o[2]
    return {"wakeups_s": round(sum(by.values()) / dt, 1), "cpu_ms_s": round(cpu / dt / 1e6, 2), "children_min": round(len(kids) * 60 / dt, 1),
            "threads": {k: round(v / dt, 2) for k, v in by.most_common(8) if v}}


def open_panel(what, hold=0.6):
    # KWin gives layer surfaces no caption: the shell's next untitled window is the panel (one opens at a time)
    title, n = PANELS[what], len(seen)
    is_panel = lambda s: s == "shelf-shell|" + ("About Finder" if title == "About" else "")
    t = time.monotonic()
    if what == "notify":
        call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify", "(susssasa{sv}i)",
             "Perf", 0, "", "Title", "Body text", [], {}, 700)
    else:
        dev("Open", what)
    spin(3, lambda: any(is_panel(s) for _, s in seen[n:]))
    hit = next((at for at, s in seen[n:] if is_panel(s)), None)
    spin(hold)
    dev("Close")
    spin({"hud": 1.9, "notify": 1.4}.get(what, 0.45))
    return None if hit is None else (hit - t) * 1000


def main():
    res = {}
    for _ in range(200):
        try:
            dev("Stats"); break
        except GLib.Error:
            time.sleep(0.1)
    watch_windows()
    if "mem" in MODES:   # quick A/B runs of the memory alone (3 min)
        spin(20)
        res["fresh"] = memory("fresh")
        for w in LIGHT:   # what somebody has opened a few minutes after logging in
            open_panel(w)
        spin(20)
        res["light"] = memory("light")
        for w in PANELS:
            open_panel(w)
        spin(5)
        res["used"] = memory("used")
    if "states" in MODES:   # the three figures to compare two builds by: after the start, after every panel once, ten minutes later
        spin(25)
        res["fresh"] = memory("fresh")
        for w in PANELS:
            open_panel(w)
        spin(5)
        res["used"] = memory("used")
        spin(int(os.environ.get("PERF_REST_S", "600")))
        res["rested"] = memory("rested")
    if "desk" in MODES:   # a desk somebody works at: apps running, a few panels and Dock sweeps; then left alone
        apps = [subprocess.Popen([f"{os.environ['PREFIX']}/bin/{a}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                for a in ("shelf-finder", "shelf-calculator", "shelf-textedit", "shelf-terminal") if os.path.exists(f"{os.environ['PREFIX']}/bin/{a}")]
        spin(12)
        for w in LIGHT + ["menu:File", "notify", "hud"]:
            open_panel(w)
        spin(20)
        res["desk"] = memory("desk")
        spin(640)   # a long rest
        res["desk_rested"] = memory("desk_rested")
        for a in apps:
            a.terminate()
    if "idle" in MODES:
        spin(25)
        res["fresh"] = memory("fresh")
        res["idle"] = wakeups(IDLE_S)
    if "prof" in MODES:   # with a sampling profiler preloaded (PERF_SHELL_ENV): dump fresh, after idling, after every panel
        spin(20); os.kill(PID, 12); spin(3); spin(IDLE_S); os.kill(PID, 12); spin(3)
        for w in PANELS:
            open_panel(w)
        os.kill(PID, 12); spin(3)
    if "profleak" in MODES:   # like prof: dumps before and after 40 openings each of three panels
        for n in (5, 40):
            for w in ("hud", "cc", "menu:apple"):
                for _ in range(n):
                    open_panel(w, 0.25)
            spin(6); os.kill(PID, 12); spin(4)
    if "leakby" in MODES:   # heap growth per opening, panel by panel (after 5 to warm up); with SHELF_PANEL_KEEP_MS=50
        res["leakby"] = {}
        for w in PANELS:
            for n in (5, 20):
                before = memory()["malloc_used"]
                for _ in range(n):
                    open_panel(w, 0.25)
                spin(5)
            res["leakby"][w] = round((memory()["malloc_used"] - before) / 20, 3)
            print("MB per opening", w, res["leakby"][w], flush=True)
    if "keepcost" in MODES:   # 12 min: what each closed panel holds after giving up its textures; with SHELF_PANEL_KEEP_MS=3600000
        spin(45)
        res["keepcost"], before = {}, memory()
        for w in PANELS:
            open_panel(w)
            spin(37)
            now = memory()
            res["keepcost"][w] = {k: round(now[k] - before[k], 1) for k in ("rss", "pss", "malloc_used", "render_threads", "items")}
            print(w, res["keepcost"][w], flush=True)
            before = now
    if "first" in MODES:   # 1 min: the first opening of every panel alone
        spin(20)
        res["first"] = {w: open_panel(w) for w in PANELS}
    if "reopen" in MODES:   # 4 min: panels that stay, opened again after they gave up their textures; with SHELF_PANEL_KEEP_MS=2000
        spin(10)
        res["reopen"] = {}
        for w in ("spotlight", "cc", "nc", "apps", "menu:apple"):
            ms, cpu = [], []
            for i in range(14):
                a = tasks()
                t = open_panel(w)
                cpu.append(sum(v[2] - a.get(k, (0, 0, 0))[2] for k, v in tasks().items()) / 1e6)
                ms.append(t)
                spin(3.2)
            kept = [x for x in ms[4:] if x is not None]   # by the fourth time it stays (SurfaceMemory::lettingGo)
            res["reopen"][w] = {"ms": statistics.median(kept or [-1]), "max": max(kept or [-1]), "cpu_ms": statistics.median(cpu[4:]), "n": len(kept)}
            print(w, res["reopen"][w], flush=True)
    if "speed" in MODES:   # 3 min: opening times, then what the open and close animations cost (needs SHELF_FRAME_PROBE)
        spin(10)
        first = {w: open_panel(w) for w in PANELS}
        again = {w: [open_panel(w) for _ in range(4)] for w in PANELS}
        res["speed"] = {w: {"first": first[w], "again": statistics.median([x for x in again[w] if x is not None] or [-1])} for w in PANELS}
        res["anim"] = {}
        probe = f"{OUT}/frames"
        for w in ("spotlight", "cc", "nc", "apps", "menu:apple"):
            spin(1)
            mark, a = os.path.getsize(probe) if os.path.exists(probe) else 0, tasks()
            for _ in range(10):
                open_panel(w, 0.7)
            spin(0.5)
            cpu = sum(v[2] - a.get(t, (0, 0, 0))[2] for t, v in tasks().items()) / 1e6
            runs = []
            if os.path.exists(probe):
                with open(probe) as f:
                    f.seek(mark)
                    runs = [{k: float(v) for k, v in re.findall(r"(\w+)=([\d.]+)", l)} for l in f if "frames=" in l]
            n = sum(r["frames"] for r in runs) or 1
            res["anim"][w] = {"cpu_ms_per_cycle": round(cpu / 10, 2), "frames": n, "cpu_ms_per_frame": round(cpu / n, 2),
                              "p50": statistics.median([r["p50"] for r in runs] or [0]), "p95": statistics.median([r["p95"] for r in runs] or [0]),
                              "late_pct": round(100 * sum(r["late"] for r in runs) / n, 1)}
    if "idle" in MODES or "open" in MODES:
        first = {w: open_panel(w) for w in PANELS}
        spin(2)
        res["used"] = memory("used")
        if "open" in MODES:
            again = {w: [open_panel(w) for _ in range(5)] for w in PANELS}
            spin(75)   # past the time a closed panel is kept
            cold = {w: open_panel(w) for w in PANELS}
            res["open"] = {w: {"first": first[w], "again": statistics.median([x for x in again[w] if x is not None] or [-1]), "cold": cold[w]} for w in PANELS}
        spin(75)
        res["settled"] = memory("settled")
        res["idle_settled"] = wakeups(IDLE_S)
        if "rest" in MODES:   # a long rest: textures and rare panels are gone
            spin(max(0, 640 - 75 - IDLE_S))
            res["rested"] = memory("rested")
            res["cold_rested"] = {w: open_panel(w) for w in PANELS}
    for m in MODES:
        if m.startswith("leak"):
            cycles = int((m + ":100").split(":")[1])
            res["leak"] = []
            for i in range(cycles + 1):
                if i % max(1, cycles // 10) == 0:
                    spin(3)
                    res["leak"].append({"cycle": i, **memory()})
                    print("leak", i, json.dumps(res["leak"][-1]), flush=True)
                if i < cycles:
                    for w in PANELS:
                        open_panel(w, 0.25)
            spin(75)
            res["leak"].append({"cycle": "settled", **memory()})
    json.dump(res, open(f"{OUT}/result.json", "w"), indent=1)
    print(json.dumps(res, indent=1))


main()
