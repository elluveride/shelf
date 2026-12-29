#!/usr/bin/env python3
"""Shading of Shelf's menus, Control Center, banner and Dock against the macOS 27 stills, as numbers: the desktop of the
stills (one wallpaper, light and dark) is put behind Shelf's surface and empty places inside it are compared.

    desktop-shading.py run BUILD OUT [--dark]      shoot, then report
    desktop-shading.py report OUT [--dark]

What was behind Apple's surface is known where another still shows the same place without it. Behind the Dock it is
interpolated per column from just above and just below; behind the dark menu's lower half, a Notes window, it is
continued from right beside the menu. The wallpaper changes with the time of day (by up to 27 levels between these
stills): a backdrop must come from a still of the same evening. The dark Dock is Style-Clear-Dark, not Dark-Automatic: there two windows
cast their shadows behind it, which made Shelf look up to 31 levels too bright. Dark: no still of Control Center or a banner exists, so only menu and Dock."""
import argparse
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "../../design/reference-pack/web/27")
W, H, BAR = 1408, 881, 28      # the stills are 2816 x 1762 at 2x; KWin keeps the backdrop below the menu bar
CC_UP = 27                     # Apple's tiles start lower in the still: a "Screenshot recently" pill stands above them
WINDOW = (412, 56, 740, 690)   # System Settings in 27-Golden-Gate-Apperance-Style-Dark.png (light appearance), pt
LUM = np.array([.2126, .7152, .0722], np.float32)
STILL = {"cc": "Finder-Control-Center", "menu": "About-This-Mac-Menu", "banner": "Finder-Eject-Warning", "dock": "Finder-Eject-Warning",
         "dark-menu": "Apperance-Dark-Automatic", "dark-dock": "Apperance-Style-Clear-Dark"}


def rgb(path):
    im = Image.open(path).convert("RGB")
    return np.asarray(im.resize((W, H), Image.BOX) if im.size != (W, H) else im, np.float32)


def still(name):
    return rgb(f"{REF}/27-Golden-Gate-{name}.png")


def backdrops(dark):
    clean = rgb(f"{REF}/clean-desktop.png")
    no_dock = still("Apperance-Style-Clear-Dark") if dark else clean.copy()
    top, bottom = no_dock[796:801].mean(0), no_dock[879:881].mean(0)
    k = np.linspace(0, 1, 78)[:, None, None]
    no_dock[801:879] = top * (1 - k) + bottom * k
    if dark:
        d, s = still("Apperance-Dark-Automatic"), still("Apperance-Style-Dark")
        menu = d.copy()
        menu[28:126, :300] = s[28:126, :300]               # widgets, without the Notes window that starts at y 126
        menu[126:330, 122:290] = d[126:330, 292:296].mean(1, keepdims=True)
    else:
        menu = still("Finder-Control-Center")              # the same evening widgets, no menu
        menu[:, 900:] = clean[:, 900:]
    return {"cc": np.roll(still("About-This-Mac-Menu"), -CC_UP, 0), "banner": clean, "window": still("About-This-Mac-Menu"), "menu": menu, "dock": no_dock}


def run(a):
    out = os.path.realpath(a.out)
    os.makedirs(out, exist_ok=True)
    mode = "dark" if a.dark else "light"
    for n, im in backdrops(a.dark).items():
        im = im.astype(np.uint8)
        Image.fromarray(np.concatenate([im[BAR:], np.repeat(im[-1:], BAR, 0)])).save(f"{out}/back-{mode}-{n}.png")
    kwin = "gdbus call --session --dest org.kde.KWin --object-path"
    sh = "gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell"
    with open(f"{out}/cover.js", "w") as f:
        f.write('for (const w of workspace.windowList()) if (w.caption === "center backdrop") { const g = w.output.geometry; '
                'w.frameGeometry = {x: g.x, y: g.y, width: g.width, height: g.height}; }')

    def scene(back, open_):
        return (f"/usr/lib/qt6/bin/qml '{HERE}/center-backdrop.qml' -- '{out}/back-{mode}-{back}.png' & Q=$!; sleep 2.5; "
                f"ID=$({kwin} /Scripting --method org.kde.kwin.Scripting.loadScript '{out}/cover.js' c$RANDOM | tr -dc 0-9); "
                f"{kwin} /Scripting/Script$ID --method org.kde.kwin.Script.run; sleep 1.5; {open_} sleep 1.5; "
                f"'{sys.executable}' '{HERE}/kwin-capture.py' '{out}/{mode}-{back}.png'; {sh}.CloseAll; sleep 0.6; kill $Q; sleep 0.5; ")

    cmd = scene("dock", "") + scene("menu", f"{sh}.OpenMenu apple;") + scene("cc", f"{sh}.ToggleControlCenter;")
    # Settings where it stands in the still (WINDOW); its own scene, because CloseAll leaves windows alone
    with open(f"{out}/place.js", "w") as f:
        f.write('for (const w of workspace.windowList()) if (String(w.desktopFileName).includes("shelf.settings") || String(w.resourceClass).includes("settings")) '
                '{ w.frameGeometry = {x: %d, y: %d, width: %d, height: %d}; workspace.activeWindow = w; }' % WINDOW)
    cmd += scene("window", f"'{os.path.realpath(a.build)}/bin/shelf-settings' --pane appearance & A=$!; sleep 3; "
                 f"ID=$({kwin} /Scripting --method org.kde.kwin.Scripting.loadScript '{out}/place.js' p$RANDOM | tr -dc 0-9); "
                 f"{kwin} /Scripting/Script$ID --method org.kde.kwin.Script.run; sleep 1; ") + "kill $A; sleep 1; "   # by PID: a name would also match the live session's window
    cmd += scene("banner", "notify-send -a Finder -i org.shelf.finder 'Disk Not Ejected Properly' 'Eject “Time Machine” before disconnecting or turning it off.';")
    env = dict(os.environ, SHOT_W=str(W), SHOT_H=str(H), SHOT_APP_CMD=cmd, SHOT_APP_WAIT="60", SHOT_APP_EXITS="1")
    env.setdefault("SHELF_ASSETS", os.path.expanduser("~/.local/share/shelf/apple-assets"))
    subprocess.run(["bash", f"{HERE}/kwin-shot.sh", a.build, f"{out}/kwin", f"{mode}-run-shade", "--", "--demo"], env=env)
    report(a)


def report(a):
    mode = "dark" if a.dark else "light"
    pre = "dark-" if a.dark else ""
    backs = backdrops(a.dark)
    rows, pixels = [], {}

    def zone(surface, name, y0, y1, x0, x1, dy=0):
        """median colour of an empty place; dy = how much higher the same place is on Shelf"""
        apple = still(STILL[pre + surface])[y0:y1, x0:x1].reshape(-1, 3)
        ours = rgb(f"{a.out}/{mode}-{surface}.png")[y0 - dy:y1 - dy, x0:x1].reshape(-1, 3)
        back = backs[surface][y0 - dy:y1 - dy, x0:x1].reshape(-1, 3)
        pixels.setdefault(surface, []).append(np.abs(apple - ours).ravel())
        p, q, b = (np.median(v, 0) for v in (apple, ours, back))
        rows.append((f"{surface}: {name}", float(b @ LUM), float(p @ LUM), float(q @ LUM), p, q))

    for y in ((93, 116) if a.dark else (69, 92, 116, 151, 165, 186, 222, 246, 270, 304)):   # between the lines of text; Shelf's menu ends at x 202
        zone("menu", f"y {y}", y, y + 5, 60, 150)
    for x in range(350, 1050, 58):
        zone("dock", f"above the icons, x {x}", 807, 811, x, x + 24)
    if not a.dark:
        for y in (170, 176):
            zone("cc", f"Bluetooth tile, right end, y {y}", y, y + 5, 1218, 1230, CC_UP)
        zone("cc", "Now Playing, top right", 84, 104, 1316, 1380, CC_UP)
        zone("cc", "Now Playing, middle", 124, 134, 1270, 1380, CC_UP)
        zone("cc", "Display, top", 382, 392, 1200, 1380, CC_UP)
        zone("cc", "Display, bottom", 428, 434, 1130, 1370, CC_UP)
        zone("cc", "Sound, top", 458, 468, 1200, 1380, CC_UP)
        for x in (1290, 1330):
            zone("banner", f"bottom right, x {x}", 106, 114, x, x + 30)
    print(f"{'':<44}{'behind':>8}{'macOS':>8}{'Shelf':>8}{'diff':>8}   macOS / Shelf colour")
    for n, b, p, q, cp, cq in rows:
        print(f"{n:<44}{b:8.1f}{p:8.1f}{q:8.1f}{q - p:+8.1f}   {cp.astype(int)} {cq.astype(int)}")
    for s in ("menu", "dock", "cc", "banner"):
        d = [q - p for n, _, p, q, _, _ in rows if n.startswith(s)]
        if d:
            print(f"{s:<8} mean {np.mean(d):+.1f}, mean |diff| {np.mean(np.abs(d)):.1f}, worst {max(d, key=abs):+.1f}")
    return {s: np.concatenate(v) for s, v in pixels.items()}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for c in ("run", "report"):
        p = sub.add_parser(c)
        if c == "run":
            p.add_argument("build")
        p.add_argument("out")
        p.add_argument("--dark", action="store_true")
    a = ap.parse_args()
    {"run": run, "report": report}[a.cmd](a)


if __name__ == "__main__":
    main()
