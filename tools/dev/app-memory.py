#!/usr/bin/env python3
"""PSS of Settings, the App Store and Jarvis with fonts opened the shell's way (shell/backend/sharedfonts.h) and FreeType's own, in turns, and
whether they look the same: every window is captured in both.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHELL_WRAP="bash tools/dev/jarvis-wrap.sh" SHOT_APP_EXITS=1 SHOT_APP_WAIT=560 SHOT_APP_CMD="python3 tools/dev/app-memory.py light 5" \\
  tools/dev/kwin-shot.sh build <out> light-run-memory          (runs per app and way, then the apps; 1 for the pictures alone)
The numbers count between the two ways only: without the graphics card textures are main memory."""
import os
import statistics
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE, RUNS = sys.argv[1], int(sys.argv[2])
assert ".cache" in os.environ["HOME"], "only in the harness's throwaway home"
PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ.update(PATH=f"{PREFIX}/bin:" + os.environ["PATH"], QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE")
DOWN = 108
APPS = {"settings": (["shelf-settings", "--pane", "appearance"], "org.shelf.settings"),
        "appstore": (["shelf-appstore", "--standalone", "--demo", "--offline"], "org.shelf.appstore"),
        "jarvis": (["shelf-jarvis", "--open"], "org.shelf.jarvis")}
ONLY = sys.argv[3:] or list(APPS)


def pss(pid):
    d = {x.split(":")[0]: int(x.split()[1]) / 1024 for x in open(f"/proc/{pid}/smaps_rollup") if ":" in x and x.rstrip().endswith("kB")}
    return d["Pss"], d["Private_Dirty"]


def run(app, shared):
    cmd, window = APPS[app]
    p = subprocess.Popen(cmd, env=os.environ | {"SHELF_SHARED_FONTS": str(int(shared))}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    g = ui.window(window, 20)
    assert g, app + " has no window"
    time.sleep(6)
    if app == "settings":      # a look around: ten panes
        for _ in range(10):
            ui.key(DOWN, 0.7)
    ui.move(4, 890, 1.5)
    first = pss(p.pid)
    pic = Image.open(ui.capture(f"memory-{app}-{'shared' if shared else 'own'}-{MODE}")).convert("RGB").crop((int(g[0]), int(g[1]), int(g[0] + g[2]), int(g[1] + g[3])))
    p.terminate()
    p.wait()
    time.sleep(1)
    return first, pic


ui.hold_pointer()
if "jarvis" in ONLY:           # one conversation, the same in every run
    said = subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Agent1", "--object-path", "/org/shelf/Agent1", "--method", "org.shelf.Agent1.Ask", "",
                           "How do I run negative splits in a race?"], check=True, capture_output=True, text=True).stdout
    APPS["jarvis"][0].append(said.split("'")[1])
    time.sleep(4)
for app in ONLY:
    got, pics = {0: [], 1: []}, {}
    for n in range(RUNS):
        for shared in ((0, 1) if n % 2 else (1, 0)):
            m, pics[shared] = run(app, shared)
            got[shared].append(m)
    # the glyphs lie elsewhere in their texture from run to run, which rounds a few edges by up to 3 of 255
    most = max(hi for _, hi in ImageChops.difference(pics[0], pics[1]).getextrema())
    ui.check(f"{app} looks the same", most <= 3, f"at most {most} of 255 apart")
    for i, what in enumerate(("PSS", "private dirty")):
        a, b = [m[i] for m in got[0]], [m[i] for m in got[1]]
        print(f"     {app} {what}: own {' '.join(f'{x:.1f}' for x in a)} | shared {' '.join(f'{x:.1f}' for x in b)} | median {statistics.median(a):.1f} -> {statistics.median(b):.1f} MB", flush=True)
ui.finish()
