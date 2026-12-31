#!/usr/bin/env python3
"""An app with a see-through window that asks for no blur gets Shelf's glass behind it when its class is in shelf-glass' BlurBehind
(kwinrc; Zen with a transparency mod is there by default); any other app stays plainly see-through. In the nested KWin:
  UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=OUT/shots SHOT_APP_CMD='python3 tools/dev/see-through.py [zen]' SHOT_APP_WAIT=120 \\
      SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-seethrough
terminal: Shelf's own Terminal at 100 %, at 70 % and at 70 % with blur (Terminal > Settings).
zen: the real Zen instead of a test window (see-through.sh prepares its throwaway profile, ZEN_TEST)."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

ZEN = "zen" in sys.argv[1:]
TERM = "terminal" in sys.argv[1:]   # Shelf's own Terminal: it asks for the blur itself
os.makedirs(os.environ["UIDRIVE_OUT"], exist_ok=True)


def behind(classes):
    subprocess.run(["kwriteconfig6", "--file", "kwinrc", "--group", "Effect-shelf-glass", "--key", "BlurBehind", *(["--delete"] if classes is None else [classes])], check=True)
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.KWin", "--object-path", "/Effects", "--method",
                    "org.kde.kwin.Effects.reconfigureEffect", "shelf-glass"], check=True, stdout=subprocess.DEVNULL)
    time.sleep(1.5)


def step(name, g, part=(0.3, 0.7, 0.4, 0.6)):
    """the largest step between neighbouring pixels in the middle of the window: stripes give a big one, blurred stripes hardly any"""
    im = Image.open(ui.capture(name)).convert("L")
    x0, x1 = (int(g["x"] + g["width"] * p) for p in part[:2])
    y0, y1 = (int(g["y"] + g["height"] * p) for p in part[2:])
    best = 0
    for y in range(y0, y1, 7):
        row = [im.getpixel((x, y)) for x in range(x0, x1)]
        best = max(best, max(abs(a - b) for a, b in zip(row, row[1:])))
    return best


qml = subprocess.Popen(["qml6", str(HERE / "see-through.qml"), *(["--", "stripes"] if ZEN or TERM else [])])
time.sleep(4)
if ZEN:
    home = os.environ["SHELF_REAL_HOME"]   # Flatpak takes the app's own folder from it
    subprocess.Popen(["flatpak", "run", "--command=/usr/bin/bash", "app.zen_browser.zen", "-c",
                      'export MOZ_DESKTOP_FILE_NAME=app.zen_browser.zen TMPDIR=$XDG_CACHE_HOME/tmp XDG_DATA_HOME="$0/data"; exec /app/zen/zen --name app.zen_browser.zen --profile "$0" --no-remote',
                      os.environ["ZEN_TEST"]], env=dict(os.environ, HOME=home, XDG_DATA_HOME=home + "/.local/share"), start_new_session=True)
    time.sleep(25)
    find = 'w.resourceClass == "app.zen_browser.zen"'
else:
    find = 'w.caption == "see-through"'
if TERM:
    conf = Path(os.environ.get("XDG_CONFIG_HOME") or os.environ["HOME"] + "/.config") / "shelf/terminal.conf"
    assert ".cache" in str(conf) or "/tmp" in str(conf), "only in the harness's throwaway home"
    conf.parent.mkdir(parents=True, exist_ok=True)
    G = {"x": 150, "y": 130, "width": 900, "height": 540}
    seen = {}
    for name, opacity, blur in (("opaque", 100, "true"), ("plain", 70, "false"), ("blurred", 70, "true")):
        conf.write_text(f"[General]\ndefault=Pro\n[profiles]\nsize=1\n1\\name=Pro\n1\\opacity={opacity}\n1\\blur={blur}\n")
        app = subprocess.Popen([str(ui.BUILD) + "/bin/shelf-terminal", "--workdir", os.environ["HOME"]])
        time.sleep(5)
        ui.kwin_js('for (const w of workspace.windowList()) { if (w.caption == "stripes") w.frameGeometry = {x: 100, y: 100, width: 1000, height: 600};'
                   ' if (w.resourceClass == "org.shelf.terminal") w.frameGeometry = {x: 150, y: 130, width: 900, height: 540}; }')
        time.sleep(2)
        seen[name] = step(f"terminal-{name}", G, (0.3, 0.7, 0.75, 0.92)), step(f"terminal-{name}-edge", G, (0.975, 0.995, 0.75, 0.92))
        app.terminate()
        app.wait()
        time.sleep(1)
    print(seen)
    for i, where in enumerate(("text area", "scroll bar and margin")):
        ui.check(f"{where}: opaque shows nothing", seen["opaque"][i] < 4, seen["opaque"][i])
        ui.check(f"{where}: see-through shows the stripes", seen["plain"][i] > 25, seen["plain"][i])
        ui.check(f"{where}: with blur they are soft", seen["blurred"][i] < seen["plain"][i] / 2, seen["blurred"][i])   # lightly: LightBlur
    qml.terminate()
    ui.finish()
    sys.exit()
info = ui.kwin_js('for (const w of workspace.windowList()) if (' + find + ') print(JSON.stringify({cls: w.resourceClass, x: w.frameGeometry.x, y: w.frameGeometry.y,'
                  ' width: w.frameGeometry.width, height: w.frameGeometry.height}))')
print("window", info)
g = json.loads(info.splitlines()[-1])
if ZEN:   # over the stripes
    ui.kwin_js('for (const w of workspace.windowList()) { if (w.caption == "stripes") w.frameGeometry = {x: 100, y: 100, width: 1000, height: 600};'
               ' if (w.resourceClass == "app.zen_browser.zen") w.frameGeometry = {x: 150, y: 130, width: 900, height: 540}; }')
    time.sleep(2)
    g = {"x": 150, "y": 130, "width": 900, "height": 540}
behind("nobody")
plain = step("see-through-plain", g)
behind(None if ZEN else json.loads(info.splitlines()[-1])["cls"])
blurred = step("see-through-blurred", g)
ui.check("without it the stripes are sharp behind the window", plain > 25, plain)
ui.check("with it they are blurred", blurred < plain / 4, blurred)
if not ZEN:
    behind(None)
    ui.check("an app that isn't in the list stays as it is", step("see-through-default", g) > 25)
qml.terminate()
if ZEN:
    run = Path(os.environ["XDG_RUNTIME_DIR"]) / ".flatpak"
    for i in [d.name for d in run.iterdir() if d.name.isdigit()] if run.is_dir() else []:   # this session's only
        subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
ui.finish()
