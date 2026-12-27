#!/usr/bin/env python3
"""The Apps view's glass on light and dark wallpapers. In Golden Gate it is dark with white text in light mode as well (27-Golden-Gate-Apps.png
is a Mac in light mode; SPEC-spotlight-apps.md 1.2, 1.3): the pill nearly black, the
panel the blurred wallpaper under 40 % of grey 43 (fitted to Apple's stills: tokens metrics.centerPanel, tools/dev/center-shading.py). Where the wallpaper
is brighter than anything in those stills, Shelf goes darker than Apple so that the names stay readable (glass.lightDim, darkDim). Nested, light or dark:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/apps-glass.py light' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT light-run-glass"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
assert ".cache" in os.environ["HOME"], "only in the harness's throwaway home"
CONF = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
W, H = 1440, 900
PANEL_W, PILL_W = 843, 520


def wallpaper(name, grey):
    folder = f"{os.environ['XDG_DATA_HOME']}/shelf/apple-assets/wallpapers/{name}"
    os.makedirs(folder, exist_ok=True)
    Image.new("RGB", (W, H), (grey,) * 3).save(f"{folder}/{name}.png")
    keep = [s for s in open(CONF).read().split("\n[") if not s.lstrip("[").startswith("Desktop]")] if os.path.exists(CONF) else []
    with open(CONF, "w") as f:
        f.write("\n[".join(keep).rstrip() + f"\n\n[Desktop]\nwallpaper={name}\n")
    time.sleep(3)


def contrast(a, b):
    def lin(v):
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    a, b = sorted((lin(a), lin(b)))
    return (b + 0.05) / (a + 0.05)


ui.hold_pointer()
ui.move(W - 30, H // 2)
for name, grey in (("fitted", 135 if MODE == "light" else 58), ("white", 250), ("dark", 40)):
    wallpaper(name, grey)
    ui.shell("ToggleApps")
    time.sleep(2)
    im = Image.open(ui.capture(f"{MODE}-apps-glass-{name}")).convert("L")
    ui.shell("CloseAll")
    time.sleep(1)
    ground = im.getpixel((30, 600))
    x = (W - PANEL_W) // 2 + 22                       # left of the icons, in the panel
    panel = sorted(im.getpixel((x, y)) for y in range(420, 700, 7))[20]
    top = next(y for y in range(60, 300) if im.getpixel((W // 2 + 60, y)) < min(90, ground - 8 if ground < 90 else 90))
    pill = im.getpixel((W // 2 + 60, top + 6))
    ink = max(im.crop(((W - PANEL_W) // 2 + 30, 380, W // 2, 410)).tobytes())       # the first row's names
    print(f"{MODE} on {ground}: pill {pill}, panel {panel} ({panel / ground:.2f}), names {ink}, contrast {contrast(ink, panel):.1f}", flush=True)
    ui.check(f"wallpaper {name} is up", abs(ground - grey) < 12, ground)
    ui.check(f"{name}: the pill is nearly black", pill < 45, pill)
    ui.check(f"{name}: names are white", ink > 235, ink)
    if name == "fitted":
        ui.check("the panel has the tint of Apple's", abs(panel - (0.6 * ground + 0.4 * 43)) <= 5, panel)
    ui.check(f"{name}: names can be read on the panel", contrast(ink, panel) >= 4.5, round(contrast(ink, panel), 1))
ui.finish()
