#!/usr/bin/env python3
"""Shading of the centre panels against the macOS 27 stills, as numbers. Puts the desktop the stills were taken on
(design/reference-pack/web/27/clean-desktop.png, put together from stills with an empty centre) behind Shelf's
Spotlight and Apps view and compares pill gradient, panel tint, blur, rims and shadow at the same places.

    center-shading.py run BUILD OUT [--dark] [--picture FILE --name NAME]    shoot, then report (own picture: only shoot)
    center-shading.py report OUT [--dark]

Shelf's Spotlight stands lower than Apple's (owner's preference), so its backdrop is moved down by the same distance.
Needs the asset pack for real icons; everything is written to OUT."""
import argparse
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "../../design/reference-pack/web/27")
W, H = 1408, 881               # the stills are 2816 x 1762 at 2x
SHIFT = round(H * .38) - 138   # tokens metrics.spotlight.topFraction; Apple: 138 pt
BAR = 28                       # KWin keeps the backdrop window below the menu bar: its picture starts there
LUM = np.array([.2126, .7152, .0722], np.float32)


def rgb(path):
    im = Image.open(path).convert("RGB")
    return np.asarray(im.resize((W, H), Image.BOX) if im.size != (W, H) else im, np.float32)


def run(a):
    out = os.path.realpath(a.out)
    os.makedirs(out, exist_ok=True)
    clean = np.asarray(Image.open(a.picture or f"{REF}/clean-desktop.png").convert("RGB").resize((W, H), Image.LANCZOS))
    down = clean if a.picture else np.concatenate([np.repeat(clean[:1], SHIFT, 0), clean[:H - SHIFT]])
    for n, im in (("back-apps", clean), ("back-spotlight", down)):
        Image.fromarray(np.concatenate([im[BAR:], np.repeat(im[-1:], BAR, 0)])).save(f"{out}/{n}.png")
    mode = "dark" if a.dark else "light"
    kwin = "gdbus call --session --dest org.kde.KWin --object-path"
    sh = "gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell"
    with open(f"{out}/cover.js", "w") as f:
        f.write('for (const w of workspace.windowList()) if (w.caption === "center backdrop") { const g = w.output.geometry; '
                'w.frameGeometry = {x: g.x, y: g.y, width: g.width, height: g.height}; }')

    def shoot(name):
        return f"'{sys.executable}' '{HERE}/kwin-capture.py' '{out}/{a.name}-{mode}-{name}.png';"

    def scene(back, steps):
        return (f"/usr/lib/qt6/bin/qml '{HERE}/center-backdrop.qml' -- '{out}/{back}.png' & Q=$!; sleep 2.5; "
                f"ID=$({kwin} /Scripting --method org.kde.kwin.Scripting.loadScript '{out}/cover.js' c$RANDOM | tr -dc 0-9); "
                f"{kwin} /Scripting/Script$ID --method org.kde.kwin.Script.run; sleep 1.5; {steps} "
                f"{sh}.CloseAll; sleep 0.6; kill $Q; sleep 0.5; ")

    cmd = scene("back-spotlight", f"{shoot('empty')} {sh}.ShowSpotlight e; sleep 2.5; {shoot('search')} {sh}.CloseAll; sleep 0.6; "
                                  f"{sh}.ShowJarvis 'why is pluto no longer a planet'; sleep 1.2; {shoot('capsule')} sleep 25; {shoot('card')}")
    cmd += scene("back-apps", f"{sh}.ToggleApps; sleep 2.5; {shoot('apps')}")
    env = dict(os.environ, SHOT_W=str(W), SHOT_H=str(H), SHOT_APP_CMD=cmd, SHOT_APP_WAIT="120", SHOT_APP_EXITS="1",
               JARVIS_MOCK_DELAY="0.5", SHELL_WRAP=f"bash {HERE}/jarvis-wrap.sh")
    env.setdefault("SHELF_ASSETS", os.path.expanduser("~/.local/share/shelf/apple-assets"))
    subprocess.run(["bash", f"{HERE}/kwin-shot.sh", a.build, f"{out}/kwin", f"{mode}-run-shade"], env=env)
    if not a.picture:
        report(a)


def report(a):
    mode = "dark" if a.dark else "light"
    clean = rgb(f"{REF}/clean-desktop.png")
    search, apps = rgb(f"{REF}/27-Golden-Gate-Spotlight-Search-v2.png"), rgb(f"{REF}/27-Golden-Gate-Apps.png")
    ours = np.roll(rgb(f"{a.out}/apple-{mode}-search.png"), -SHIFT, 0)
    ours_apps = rgb(f"{a.out}/apple-{mode}-apps.png")
    rows, pixels = [], []
    for shot in (ours, ours_apps):   # the same desktop at the same place, or nothing below means anything
        off = float(np.abs(shot[430:570, 60:200] - clean[430:570, 60:200]).mean())
        if off > 3:
            sys.exit(f"the backdrop is not where it belongs: {off:.1f} levels off beside the panel")

    def light(im, sl):
        return float((im[sl] @ LUM).mean())

    def box(y0, y1, x0, x1):
        return slice(y0, y1), slice(x0, x1)

    def zone(name, apple, shelf, sl):
        pixels.append(np.abs(apple[sl] - shelf[sl]).ravel())
        colour = np.abs(apple[sl].reshape(-1, 3).mean(0) - shelf[sl].reshape(-1, 3).mean(0)).max()
        rows.append((name, light(apple, sl), light(shelf, sl), light(shelf, sl) - light(apple, sl), colour))

    for y in (142, 150, 162, 174, 186, 198, 210, 221):
        zone(f"pill, {y - 138} pt from its top", search, ours, box(y - 1, y + 2, 650, 880))
    zone("pill rim, top", search, ours, box(138, 139, 560, 860))
    zone("pill rim, bottom", search, ours, box(223, 224, 560, 860))
    for y in (300, 350, 400, 450, 500):   # further down Shelf's lower panel is over its Dock
        zone(f"results panel, left margin, y {y}", search, ours, box(y, y + 30, 447, 455))
        zone(f"results panel, right margin, y {y}", search, ours, box(y, y + 30, 951, 954))   # right of that is Shelf's scroll bar
    zone("panel rim, left", search, ours, box(300, 560, 444, 445))
    for x in (300, 412, 526, 640, 756, 870, 984, 1095):
        zone(f"Apps panel between icons, x {x}", apps, ours_apps, box(450, 480, x - 4, x + 5))
    # the desktop around the panels, in % of the clean one. Below: Apps (under Shelf's Spotlight is the Dock)
    for name, sl, theirs, mine in (
            ("above the pill, 2 pt", box(134, 137, 560, 860), search, ours),
            ("above the pill, 12 pt", box(124, 128, 560, 860), search, ours),
            ("left of the panel, 3 pt", box(420, 560, 440, 443), search, ours),
            ("left of the panel, 16 pt", box(420, 560, 426, 430), search, ours),
            ("left of the panel, 32 pt", box(420, 560, 410, 414), search, ours),
            ("below Apps, 3 pt", box(757, 759, 420, 1000), apps, ours_apps),
            ("below Apps, 16 pt", box(769, 773, 420, 1000), apps, ours_apps),
            ("below Apps, 32 pt", box(785, 789, 420, 1000), apps, ours_apps)):
        x, y = (100 * light(im, sl) / light(clean, sl) for im in (theirs, mine))
        rows.append((name + " (% of the desktop)", x, y, y - x, 0))
    print(f"{'':<48}{'macOS':>8}{'Shelf':>8}{'diff':>8}{'max RGB':>9}")
    for n, x, y, d, c in rows:
        print(f"{n:<48}{x:8.1f}{y:8.1f}{d:+8.1f}{c:9.1f}")
    worst = max(rows, key=lambda r: abs(r[3]))
    print(f"mean |diff| {np.mean([abs(r[3]) for r in rows]):.1f}, worst {worst[3]:+.1f} ({worst[0]}); levels of 255")
    return {"centre panels": np.concatenate(pixels)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for c in ("run", "report"):
        p = sub.add_parser(c)
        if c == "run":
            p.add_argument("build")
        p.add_argument("out")
        p.add_argument("--dark", action="store_true")
        p.add_argument("--picture")
        p.add_argument("--name", default="apple")
    a = ap.parse_args()
    {"run": run, "report": report}[a.cmd](a)


if __name__ == "__main__":
    main()
