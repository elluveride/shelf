#!/usr/bin/env python3
"""Finder with 10,000 files: the frames of Column view while it scrolls, beside List view and beside a folder of 200 files, which
shows what this session can do at all: wheel, a held arrow key, dragging the scroll bar; and the arrow key through 300 folders.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/finder-columns.py dark' SHOT_APP_WAIT=400 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-columns
COLUMNS_HZ=240  the nested display's rate (its frames are the budget)      COLUMNS_TURNS=2  every case is measured so often, in turns
COLUMNS_ONLY=big  only Column view with all files: wheel and key, for the work per frame
COLUMNS_FILES=10000        COLUMNS_STALLS=<ms>  also write down what Finder does whenever it doesn't answer for so long (stallwatch)
The work of a frame is processor time (framewatch.cpp): what Finder's own thread and the hand-over to the drawing thread take, without the
drawing. It has to fit 4 ms, a frame at 240 Hz. Drawn in software a session reaches about 100 frames a second, so a frame of a scroll
carries the rows of two or three: 95 of 100 may take that many times 4 ms, and the usual one still has to fit 4 ms as it is.
A frame is late when the next comes over 1.5 refreshes after it. Fails when Column view with all files is late much more often than
with 200, or stands still for over 50 ms while it scrolls."""
import os
import statistics
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
env = lambda k, d: int(os.environ.get("COLUMNS_" + k, d))  # noqa: E731
HZ, TURNS, FILES, STALLS = env("HZ", 240), env("TURNS", 2), env("FILES", 10000), env("STALLS", 0)
RUN, HOME = os.environ["XDG_RUNTIME_DIR"], os.environ["HOME"]
assert HOME != os.environ.get("SHELF_REAL_HOME"), "nested session only"
subprocess.run([f"{ui.HERE}/stallwatch/build.sh", RUN + "/watch"], check=True)
FINDER = os.path.dirname(RUN) + "/prefix/bin/shelf-finder"
KINDS = ["txt", "pdf", "jpg", "py", "zip", "md", "csv", "mp3"]


def fill(name, n, folders=False):
    d = f"{HOME}/Columns/{name}"
    os.makedirs(d, exist_ok=True)
    for i in range(n):
        if folders:
            os.makedirs(f"{d}/Folder {i:05}", exist_ok=True)
            for k in range(12):
                open(f"{d}/Folder {i:05}/Note {k}.txt", "w").close()
        else:
            open(f"{d}/Measurement {i:05} of the track season.{KINDS[i % len(KINDS)]}", "w").close()
    return d


big, small, folders = fill("Many", FILES), fill("Few", 200), fill("Folders", 300, True)
if HZ != 60:
    subprocess.run(["sh", "-c", f"kscreen-doctor output.1.addCustomMode.1440.900.{HZ * 1000}.reduced; sleep 1; kscreen-doctor output.1.mode.2"], stdout=subprocess.DEVNULL)
    time.sleep(2)
BUDGET = 1000 / HZ
ui.hold_pointer()
results = {}


def frames(log):
    return [int(x.split(" ", 1)[0]) / 1e6 for x in open(log)] if os.path.exists(log) else []


def measured(log, name, do, need=60):
    t = time.monotonic_ns() / 1e6
    do()
    f = [x for x in frames(log) if x >= t]
    gaps = sorted(b - a for a, b in zip(f, f[1:]) if b - a < 1000)
    if len(gaps) < need:
        ui.check(f"{name}: it scrolls", False, len(gaps))
        return
    late = 100 * sum(g > 1.5 * BUDGET for g in gaps) / len(gaps)
    r = {"n": len(gaps), "median": statistics.median(gaps), "p95": gaps[int(len(gaps) * .95)], "p99": gaps[int(len(gaps) * .99)], "max": gaps[-1], "late": late}
    work = sorted((int(a) + int(b)) / 1e6 for s, a, b in (l.split() for l in open(log + ".work")) if int(s) / 1e6 >= t)
    r |= {"work": statistics.median(work), "work95": work[int(len(work) * .95)], "work99": work[int(len(work) * .99)], "workmax": work[-1]}
    results.setdefault(name, []).append(r)
    print(f"info {name:34} {r['n']:5} frames, ms: median {r['median']:5.2f}  95 % {r['p95']:5.2f}  99 % {r['p99']:6.2f}  longest {r['max']:6.1f}   late {late:4.1f} %   work: median {r['work']:5.2f}  95 % {r['work95']:5.2f}  99 % {r['work99']:5.2f}  most {r['workmax']:5.1f}  load {os.getloadavg()[0]:.0f}", flush=True)


def window(view, folder, shot):
    log = f"{RUN}/frames-{view}-{os.path.basename(folder)}-{time.time():.0f}"
    p = subprocess.Popen([FINDER, "--view", view, folder], env=dict(os.environ, FRAMEWATCH_LOG=log, FRAMEWATCH_WORK=log + ".work", LD_PRELOAD=RUN + "/watch/framewatch.so" + (" " + RUN + "/watch/stallwatch.so" if STALLS else ""),
                         **({"STALLWATCH_LOG": log + ".stalls", "STALLWATCH_MS": str(STALLS)} if STALLS else {})), start_new_session=True,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ui.check("Finder opens", ui.window(os.path.basename(folder), 30) is not None)
    ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).includes("finder")) { w.frameGeometry = { x: 150, y: 60, width: 1100, height: 700 }; workspace.activeWindow = w; }')
    time.sleep(3.5)
    x, y = (150 + 330, 420)
    tag = f"{view}, " + (f"{FILES} files" if folder == big else "200 files" if folder == small else "300 folders")
    ui.click(x, y, 0.8)
    if shot:
        ui.capture(f"columns-{MODE}-{view}-{os.path.basename(folder)}")
    down = lambda: [ui.pointer("wheel", s * 45, 12, 60) for s in ([1] * 8 if folder == big else [1, -1] * 4)]  # noqa: E731
    measured(log, f"{tag}: wheel", down)
    measured(log, f"{tag}: key held", lambda: ui.pointer("keydown", 108, "wait", 3500, "keyup", 108), 20)
    if folder == big:
        gx = 150 + (158 + 244 - 5 if view == "columns" else 1100 - 7)
        measured(log, f"{tag}: scroll bar dragged", lambda: ui.pointer("move", gx - 3, 200, "wait", 300, "move", gx, 180, "wait", 200, "down", *sum((["move", gx, 180 + i * 4, "wait", 16] for i in range(120)), []), "up"), 20)
    p.terminate()
    p.wait()
    time.sleep(1)


for turn in range(TURNS):
    if os.environ.get("COLUMNS_ONLY") == "big":
        window("columns", big, turn == 0)
        continue
    window("columns", small, turn == 0)
    window("columns", big, turn == 0)
    window("columns", folders, turn == 0)   # an arrow key opens each folder in the next column
    window("list", big, turn == 0)
best = {k: min(v, key=lambda r: r["late"]) for k, v in results.items()}
for what in ("wheel", "key held"):
    few, many = best.get(f"columns, 200 files: {what}"), best.get(f"columns, {FILES} files: {what}")
    if few and many:
        ui.check(f"columns, {what}: {FILES} files as smooth as 200", many["late"] <= few["late"] + 5 and many["p95"] <= few["p95"] * 1.35 + 0.5, (many, few))
    if many:
        carries = 1 if what == "key held" else max(1, many["median"] / (1000 / 240))
        ui.check(f"columns, {what}: the work of a frame fits 4 ms", many["work"] <= 4 and many["work95"] <= 4 * max(1.5, carries), many)
    if few and many:
        ui.check(f"columns, {what}: never stands still", many["max"] < max(50, few["max"] * 1.5), many["max"])
opening = best.get("columns, 300 folders: key held")
if opening:   # the key repeats every 40 ms: a step has to be done by then
    ui.check("arrow through folders, each opened beside it: keeps up with the key", opening["p95"] < 60, opening)
ui.finish()
