#!/usr/bin/env python3
"""Every app window at 100, 125 and 150 % (or WALK_SCALES=2, with SHOT_W=2880 SHOT_H=1800): it opens, it follows Dark Mode (from the start, without the KDE platform theme too, and
when the mode changes under it), and Terminal's block graphics have no seams. Run like apps-round-e2e.py:
  SHOT_APP_CMD="UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> python3 tools/dev/scale-walk.py dark [part...]" \\
  SHOT_APP_EXITS=1 SHOT_APP_WAIT=600 tools/dev/kwin-shot.sh build <out> dark-run-scales
parts: apps modes blocks"""
import os
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
parts = sys.argv[2:] or ["apps", "modes", "blocks"]
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
KDE = {"QT_QPA_PLATFORMTHEME": "kde", "XDG_CURRENT_DESKTOP": "KDE", "QT_FORCE_STDERR_LOGGING": "1"}
os.environ["PATH"] = f"{ui.BUILD}/bin:" + os.environ["PATH"]
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
(docs / "Plan.txt").write_text("Easy miles\n")
Image.new("RGB", (300, 200), "#4477aa").save(docs / "Track.png")
with zipfile.ZipFile(docs / "Fine.zip", "w") as z:
    z.writestr("a.txt", "1")
(docs / "Broken.zip").write_bytes((docs / "Fine.zip").read_bytes()[:40])   # all of a.txt is in it, but not the end
scale = 1.0
SCALES = [float(s) for s in os.environ.get("WALK_SCALES", "").split()]


def set_scale(s):
    global scale
    r = subprocess.run(["kscreen-doctor", f"output.1.scale.{s}"], capture_output=True, text=True)
    time.sleep(1.5)
    out = ui.kwin_js("print(workspace.activeScreen.devicePixelRatio)")
    scale = float(out.splitlines()[-1]) if out else s
    ui.check(f"scale {s}", abs(scale - s) < 0.01, (out, r.stderr[-200:]))


def start(cmd, env=None):
    log = open(f"{ui.OUT}/{mode}-scale-{cmd[0]}.log", "a")
    return subprocess.Popen(cmd, env=os.environ | (KDE if env is None else env), stdout=log, stderr=log)


def stop(p):
    p.terminate()
    try:
        p.wait(4)
    except subprocess.TimeoutExpired:
        p.kill()
    time.sleep(0.4)


def crop(name, g):
    path = ui.capture(name)
    im = Image.open(path).convert("RGB")
    k = scale
    im = im.crop([round(v * k) for v in (g[0], g[1], g[0] + g[2], g[1] + g[3])])
    im.save(path)
    return im


def light(im, box=(0.3, 0.45, 0.9, 0.9)):
    """Median brightness of the middle of the page."""
    a = im.convert("L").crop([round(b * (im.width, im.height)[i % 2]) for i, b in enumerate(box)])
    px = sorted(a.tobytes())
    return px[len(px) // 2]


APPS = [("shelf-textedit", ["Plan.txt"], "org.shelf.textedit"), ("shelf-preview", ["Track.png"], "org.shelf.preview"), ("shelf-terminal", [], "org.shelf.terminal"),
        ("shelf-activity-monitor", [], "org.shelf.activitymonitor"), ("shelf-calculator", [], "org.shelf.calculator"), ("shelf-finder", ["."], "org.shelf.finder"),
        ("shelf-archive-utility", ["Broken.zip"], "org.shelf.archiveutility"), ("shelf-archive-utility", [], "org.shelf.archiveutility")]


def apps():
    for s in SCALES or (1.0, 1.25, 1.5):
        set_scale(s)
        for exe, args, app in APPS:
            p = start([exe, *[str(docs / a) for a in args]])
            g = ui.window(app, 10)
            time.sleep(1.2)
            what = f"{exe} {' '.join(args)}".strip()
            ui.check(f"{s}: {what} opens a window", g is not None, g or f"exit {p.poll()}; " + ui.kwin_js("for (const w of workspace.windowList()) print(w.resourceClass + '|' + w.caption)").replace("\n", " "))
            if g:
                g = ui.window(app, 0)
                im = crop(f"scale-{s}-{exe[6:]}{'-panel' if exe.endswith('utility') and not args else ''}-{mode}", g)
                v = light(im)
                if "preview" not in exe:
                    ui.check(f"{s}: {what} is {mode}", (v < 110) == (mode == "dark"), v)
            stop(p)


def modes():
    """TextEdit's page and the other widget apps: with and without the platform theme, and turned over while open."""
    other = "light" if mode == "dark" else "dark"
    plain = {"QT_FORCE_STDERR_LOGGING": "1"}
    for label, env in (("platform theme", KDE), ("none", plain)):
        for i in range(4):      # it was "sometimes"
            p = start(["shelf-textedit", str(docs / "Plan.txt")], env)
            g = ui.window("org.shelf.textedit", 10)
            time.sleep(0.8)
            v = light(crop(f"mode-textedit-{label.split()[0]}-{mode}", g)) if g else None
            ui.check(f"TextEdit, {label}, start {i + 1}: {mode}", v is not None and (v < 110) == (mode == "dark"), v)
            stop(p)
    for exe, args, app in APPS[:4]:
        p = start([exe, *[str(docs / a) for a in args]])
        g = ui.window(app, 10)
        time.sleep(1)
        for to in (other, mode):
            ui.shell("SetDark", "true" if to == "dark" else "false")
            since, v = time.time(), None
            while time.time() < since + 8 and (v is None or (v < 110) != (to == "dark")):
                time.sleep(0.4)
                v = light(crop(f"turned-{exe[6:]}-{to}", ui.window(app, 0)), (0.3, 0.45, 0.9, 0.9) if "preview" not in exe else (0.03, 0.6, 0.12, 0.95))
            ui.check(f"{exe} turns {to} while open", (v < 110) == (to == "dark"), f"{v} after {time.time() - since:.1f} s")
        stop(p)


def seams(im):
    """Rows and columns inside the block that aren't its colour (the block is the biggest bright area)."""
    g = im.convert("RGB")
    g = g.crop((0, round(40 * scale), g.width, g.height))    # not the red light
    w, h = g.size
    px = g.load()
    hit = [(x, y) for y in range(h) for x in range(w) if px[x, y][0] > 150 and px[x, y][1] < 110 and px[x, y][2] < 110]
    if len(hit) < 1000:
        return None
    x0, x1 = min(x for x, _ in hit), max(x for x, _ in hit)
    y0, y1 = min(y for _, y in hit), max(y for _, y in hit)
    ref = px[(x0 + x1) // 2 + 1, (y0 + y1) // 2 + 1]
    top = max(sum(px[x, y][0] for x in range(x0 + 4, x1 - 4)) for y in range(y0 + 2, y1 - 2)) / (x1 - x0 - 8)
    rows = [y - y0 for y in range(y0 + 2, y1 - 2) if sum(px[x, y][0] for x in range(x0 + 4, x1 - 4)) / (x1 - x0 - 8) < top - 6]
    side = max(sum(px[x, y][0] for y in range(y0 + 4, y1 - 4)) for x in range(x0 + 2, x1 - 2)) / (y1 - y0 - 8)
    cols = [x - x0 for x in range(x0 + 2, x1 - 2) if sum(px[x, y][0] for y in range(y0 + 4, y1 - 4)) / (y1 - y0 - 8) < side - 6]
    return {"size": (x1 - x0 + 1, y1 - y0 + 1), "rows": rows, "cols": cols, "ref": ref}


def blocks():
    script = docs / "blocks.sh"
    script.write_text("clear\nfor i in 1 2 3 4 5 6 7 8; do printf '\\033[31m'; for j in $(seq 24); do printf '\\xe2\\x96\\x88'; done; printf '\\033[0m\\n'; done\nsleep 60\n")
    for s in SCALES or (1.0, 1.25, 1.5, 1.75):
        set_scale(s)
        p = start(["shelf-terminal", "-e", "bash", str(script)])
        g = ui.window("org.shelf.terminal", 10)
        time.sleep(2.5)
        got = seams(crop(f"blocks-{s}-{mode}", ui.window("org.shelf.terminal", 0)))
        ui.check(f"{s}: no seams between blocks", got is not None and not got["rows"] and not got["cols"], got)
        stop(p)


ui.hold_pointer()
time.sleep(3)
for part in parts:
    globals()[part]()
set_scale(1.0)
ui.finish()
