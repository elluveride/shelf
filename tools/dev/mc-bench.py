#!/usr/bin/env python3
"""Mission Control's cost per frame, two builds of the effect taken in turn in one and the same session:
  tools/dev/mc-bench.py run <build> <out> <rounds> <ui folder A> <ui folder B> [<ui folder C> ...]
starts a nested KWin with two outputs at 1920x1080 and 239.76 Hz and 24 windows on them, then opens and closes Mission Control
with each of them in turn, there and back (A B B A ...), <rounds> times. A folder is a package/contents/ui of kwin/effects/missioncontrol (MCTokens.qml from the
build is added). Other programs load this PC, so what counts is KWin's own CPU time: `open` = ms of its main thread
in the first 150 ms (the view is built), `main` and `cpu` = ms of the main thread and of all threads per frame while the windows move. The
gaps between frames are printed too, but a virtual output has no scan-out and no vblank deadline."""
import json
import math
import os
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
MHZ, W, H, WINDOWS, SWIPE = 239760, 1920, 1080, int(os.environ.get("MC_WINDOWS", "24")), 300.0
NAMES = "abcdefghijkl"
TICK = os.sysconf("SC_CLK_TCK")


def outer(build, out, rounds, *folders):
    build, out = Path(build).resolve(), Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(out / "data", ignore_errors=True)
    for name, ui_dir in zip(NAMES, folders):
        top = out / f"data/kwin/effects/org.shelf.mcbench.{name}"      # KWin only knows the effects that are there when it starts
        d = top / "contents/ui"
        shutil.rmtree(top, ignore_errors=True)
        shutil.copytree(HERE.parents[1] / "kwin/effects/missioncontrol/package", top)
        shutil.rmtree(d)
        shutil.copytree(ui_dir, d)
        shutil.copy(build / "generated/kwin/missioncontrol/MCTokens.qml", d)
        meta = top / "metadata.json"
        j = json.loads(meta.read_text())
        j["KPlugin"]["Id"] = f"org.shelf.mcbench.{name}"
        j["KPlugin"]["EnabledByDefault"] = False
        meta.write_text(json.dumps(j))
    env = os.environ | {"UIDRIVE_BUILD": str(build), "UIDRIVE_OUT": str(out), "XDG_DATA_DIRS": f"{out}/data:" + os.environ.get("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), "SHOT_W": str(W), "SHOT_H": str(H), "SHOT_KWIN_ARGS": "--output-count 2",
                        "SHOT_APP_WAIT": "560", "SHOT_APP_EXITS": "1", "SHOT_APP_CMD": f"python3 '{HERE}/mc-bench.py' inner '{out}' {rounds} {len(folders)}"}
    if env.get("MC_SAMPLER"):      # KWin's file has a capability, which hides the process from samplers: a plain copy has none
        (out / "bin").mkdir(exist_ok=True)
        shutil.copyfile(shutil.which("kwin_wayland"), out / "bin/kwin_wayland")
        (out / "bin/kwin_wayland").chmod(0o755)
        env["PATH"] = f"{out}/bin:" + env["PATH"]
    (out / "result.json").unlink(missing_ok=True)
    with open(out / "harness.log", "w") as log:
        subprocess.run([HERE / "kwin-shot.sh", build, out / "run", f"{os.environ.get('MC_MODE', 'dark')}-run-mcbench"], env=env, stdout=log, stderr=log)
    print((out / "run").glob("run-*.log").__next__().read_text())
    from PIL import Image, ImageChops
    same = (out / "result.json").exists()
    for other in NAMES[1:len(folders)]:
        for shot in ("open", "part25", "part60"):
            a, b = (Image.open(out / f"{shot}-{n}.png").convert("RGB") for n in ("a", other))
            off = max(hi for _lo, hi in ImageChops.difference(a, b).getextrema())
            same = same and off <= 3
            print(f"{shot}: {other.upper()} differs from A by at most {off} of 255")
    print("RESULT ok" if same else "RESULT FAILED: they don't look the same")
    sys.exit(not same)


def ran(pid):
    """ms the main thread and all threads of the process were on a CPU"""
    of = lambda t: int(Path(f"/proc/{pid}/task/{t}/schedstat").read_text().split()[0]) / 1e6  # noqa: E731
    total = 0
    for t in os.listdir(f"/proc/{pid}/task"):
        try:
            total += of(t)
        except OSError:
            pass
    return of(pid), total


def inner(out, rounds, count):
    import dbus
    sys.path.insert(0, str(HERE))
    import uidrive as ui
    out = Path(out)
    bus = dbus.SessionBus()
    kwin = lambda path, i: dbus.Interface(bus.get_object("org.kde.KWin", path), i)  # noqa: E731
    pid = int(bus.get_object("org.freedesktop.DBus", "/").GetConnectionUnixProcessID("org.kde.KWin", dbus_interface="org.freedesktop.DBus"))
    doctor = lambda *a: subprocess.run(["kscreen-doctor", *a], capture_output=True, text=True).stdout  # noqa: E731
    for o in json.loads(doctor("-j"))["outputs"]:
        doctor(f"output.{o['name']}.addCustomMode.{W}.{H}.{MHZ}.reduced")
        time.sleep(1)
        mode = max(next(x for x in json.loads(doctor("-j"))["outputs"] if x["name"] == o["name"])["modes"], key=lambda m: m["refreshRate"])
        doctor(f"output.{o['name']}.mode.{mode['id']}")
        time.sleep(1)
    qml = out / "windows.qml"
    qml.write_text("import QtQuick\nimport QtQuick.Window\nItem { Repeater { model: %d; Item { required property int index; Window { visible: true; width: 900; height: 620;"
                   " title: 'bench ' + index; color: Qt.hsla(index / 24, 0.45, 0.6, 1); Grid { anchors.fill: parent; anchors.margins: 40; columns: 12; spacing: 12;"
                   " Repeater { model: 96; Text { required property int index; text: 'Shelf ' + index; font.pixelSize: 15 } } } } } } }\n" % WINDOWS)
    apps = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(qml)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(6)
    placed = ui.kwin_js("let n = 0; for (const w of workspace.windowList()) if (w.caption.startsWith('bench')) { const s = n % 2, k = Math.floor(n / 2);"
                        " w.frameGeometry = {x: s * 1920 + 40 + (k % 4) * 300, y: 50 + Math.floor(k / 4) * 170 + (k % 4) * 20, width: 900, height: 620}; ++n } print(n)")
    print("windows", placed.splitlines()[-1])
    fx = kwin("/Effects", "org.kde.kwin.Effects")
    fr = kwin("/ShelfFrames", "org.shelf.Frames")
    accel = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/component/kwin"), "org.kde.kglobalaccel.Component")
    fingers = kwin("/ShelfDevInput", "org.shelf.DevInput")
    ui.hold_pointer()
    names = {n: f"org.shelf.mcbench.{n}" for n in NAMES[:int(count)]}
    got = {n: [] for n in names}

    def load(which):
        for n in ["org.shelf.missioncontrol", *names.values()]:
            if fx.isEffectLoaded(n):
                fx.unloadEffect(n)
        time.sleep(0.5)
        assert fx.loadEffect(names[which]), which
        time.sleep(4)       # it decodes its pictures 3 s later
        toggle()            # shaders and textures are made on first use
        if not (out / f"open-{which}.png").exists():
            ui.capture(f"open-{which}")     # what is measured
            for part in (0.25, 0.6):        # and on the way, held there by the fingers: both builds have to look the same
                fingers.SwipeBegin(3)
                for _ in range(10):
                    fingers.SwipeUpdate(0.0, SWIPE * part / 10)
                    time.sleep(0.02)
                time.sleep(0.4)
                ui.capture(f"part{int(part * 100)}-{which}")
                for _ in range(10):
                    fingers.SwipeUpdate(0.0, -SWIPE * part / 10)
                    time.sleep(0.02)
                fingers.SwipeEnd()
                time.sleep(1)
        toggle()

    def toggle(wait=1.1):
        accel.invokeShortcut("Shelf Mission Control")
        time.sleep(wait)

    def stats(raw):
        gaps = sorted(d for o in raw["outputs"] for d in o["intervalsMs"] if d <= 100)
        period = 1e6 / MHZ
        return {"frames": sum(o["frames"] for o in raw["outputs"]), "median": statistics.median(gaps), "p95": gaps[int(len(gaps) * 0.95)],
                "late": 100 * sum(round(d / period) - 1 for d in gaps if d > 1.5 * period) / len(gaps), "hz": [o["refreshHz"] for o in raw["outputs"]]}

    def measure(which):
        """opening: CPU from the key to 150 ms later, when the view has been built and moves. moving: half closed again and
        again, so that nothing is built or torn down: three fingers that go to and fro and never lift"""
        opening = []
        for _ in range(3):
            m0, _c = ran(pid)
            if os.environ.get("MC_SAMPLER"):
                (out / f"maps-open-{which}").write_text(Path(f"/proc/{pid}/maps").read_text())
                subprocess.Popen([os.environ["MC_SAMPLER"], str(pid), "0.15"], stdout=open(out / f"stacks-open-{which}", "a"))
            toggle(0.15)
            opening.append(ran(pid)[0] - m0)
            time.sleep(1)
            if _ < 2:
                toggle()
        fr.Start()
        m0, c0 = ran(pid)
        sampler = os.environ.get("MC_SAMPLER")     # a program that takes <pid> <seconds> and writes the main thread's stacks
        if sampler:
            (out / f"maps-{which}").write_text(Path(f"/proc/{pid}/maps").read_text())
            sampler = subprocess.Popen([sampler, str(pid), "3.6"], stdout=open(out / f"stacks-{which}", "a"))
        fingers.SwipeBegin(3)
        t0, y = time.monotonic(), 0.0
        while (t := time.monotonic() - t0) < 3.8:       # 5 % to 75 % of the way back to the desktop, 1.3 times a second
            want = SWIPE * (0.4 - 0.35 * math.cos(t * 8))
            fingers.SwipeUpdate(0.0, want - y, ignore_reply=True)
            y = want
            time.sleep(0.003)
        m1, c1 = ran(pid)
        r = stats(json.loads(str(fr.Stop())))
        fingers.SwipeUpdate(0.0, SWIPE - y)
        fingers.SwipeEnd()
        time.sleep(1)
        return r | {"open": statistics.median(opening), "main": (m1 - m0) / r["frames"], "cpu": (c1 - c0) / r["frames"]}
    there = list(names)
    order = [n for i in range(int(rounds)) for n in (there if i % 2 == 0 else there[::-1])]
    for which in order:
        load(which)
        got[which].append(measure(which))
        print(which, json.dumps({k: round(v, 2) if isinstance(v, float) else v for k, v in got[which][-1].items()}), "load", os.getloadavg()[0], flush=True)
    apps.terminate()
    (out / "result.json").write_text(json.dumps(got, indent=1))
    for k in ("open", "main", "cpu", "median", "p95", "late", "frames"):
        row = f"{k:7}"
        for n in names:
            v = [r[k] for r in got[n]]
            pairs = [y / x for x, y in zip([r[k] for r in got["a"]], v) if x]
            row += f"  {n.upper()} {statistics.median(v):7.2f}" + (f" (x{statistics.median(pairs):.2f}, {min(pairs):.2f}-{max(pairs):.2f})" if n != "a" and pairs else "")
        print(row)


if __name__ == "__main__":
    {"run": outer, "inner": inner}[sys.argv[1]](*sys.argv[2:])
