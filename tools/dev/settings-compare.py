#!/usr/bin/env python3
"""System Settings side-by-side against the 512 Pixels Golden Gate references (all light, @2x).

    settings-compare.py SHOTDIR OUTDIR [pane ...]

SHOTDIR holds kwin-shot.sh captures taken @2x (QT_SCALE_FACTOR=2 (see settings-shots.sh), named
<light|dark>-settings_<pane>.png. The Shelf window is found by its traffic lights (close centre = window + 26 pt),
cropped to the reference window size, and stacked reference | Shelf light | Shelf dark into OUTDIR/<pane>.png.
Also writes OUTDIR/<pane>-diff.png (abs difference, light only). Output stays out of git (Apple screenshots).
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw

REPO = Path(__file__).resolve().parents[2]
REFS = REPO / "design/reference-pack/web/27"
# Reference window rect in px (@2x) inside every 27-Golden-Gate-Settings-*.png (shadow margins 112/76 px).
REF_RECT = (112, 76, 112 + 1480, 76 + 1380)
SCALE = 2
TRAFFIC_CENTER = 26      # metrics.settings.trafficCenter (pt)
PANES = {
    "wifi": "Wi-Fi", "bluetooth": "Bluetooth", "network": "Network", "battery": "Battery", "general": "General",
    "appearance": "Appearance", "displays": "Display", "menubar": "Menu-Bar", "wallpaper": "Wallpaper",
    "notifications": "Notifications", "sound": "Sound", "keyboard": "Keyboard",
}


def find_window(img: Image.Image):
    """Top-left of the Settings window in px: the close light's centre minus 26 pt."""
    a = np.asarray(img.convert("RGB")).astype(int)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    red = (r > 200) & (g > 80) & (g < 150) & (b > 70) & (b < 140)
    yellow = (r > 220) & (g > 170) & (b < 110)
    ys, xs = np.nonzero(red)
    best = None
    for y, x in zip(ys[::7], xs[::7]):
        # a light is a ~28 px disc; the minimise light sits 23 pt to the right
        win = red[max(0, y - 30):y + 30, max(0, x - 30):x + 30]
        if win.sum() < 300:
            continue
        cy, cx = np.argwhere(win).mean(axis=0) + (max(0, y - 30), max(0, x - 30))
        cy, cx = int(round(cy)), int(round(cx))
        yx = cx + 23 * SCALE
        if yellow[max(0, cy - 4):cy + 4, max(0, yx - 4):yx + 4].sum() < 10:
            continue
        cand = (cx - TRAFFIC_CENTER * SCALE, cy - TRAFFIC_CENTER * SCALE)
        if best is None or cand[1] < best[1]:
            best = cand
        break
    return best


def crop_window(path: Path):
    img = Image.open(path).convert("RGB")
    o = find_window(img)
    if o is None:
        return None
    w, h = REF_RECT[2] - REF_RECT[0], REF_RECT[3] - REF_RECT[1]
    return img.crop((o[0], o[1], o[0] + w, o[1] + h))


def label(img: Image.Image, text: str) -> Image.Image:
    out = Image.new("RGB", (img.width, img.height + 40), (24, 24, 26))
    out.paste(img, (0, 40))
    ImageDraw.Draw(out).text((12, 12), text, fill=(235, 235, 240))
    return out


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print(__doc__)
        return 2
    shots, out = Path(argv[0]), Path(argv[1])
    out.mkdir(parents=True, exist_ok=True)
    panes = argv[2:] or list(PANES)
    for pane in panes:
        ref = Image.open(REFS / f"27-Golden-Gate-Settings-{PANES[pane]}.png").convert("RGB").crop(REF_RECT)
        tiles = [label(ref, f"Golden Gate {PANES[pane]} (@2x)")]
        light = None
        for mode in ("light", "dark"):
            p = shots / f"{mode}-settings_{pane.replace('/', '_')}.png"
            c = crop_window(p) if p.exists() else None
            if c is None:
                print(f"{pane}: no window in {p.name}")
                continue
            if mode == "light":
                light = c
            tiles.append(label(c, f"Shelf {mode}"))
        sheet = Image.new("RGB", (sum(t.width for t in tiles) + 8 * (len(tiles) - 1), max(t.height for t in tiles)),
                          (60, 60, 64))
        x = 0
        for t in tiles:
            sheet.paste(t, (x, 0))
            x += t.width + 8
        sheet.save(out / f"{pane}.png")
        if light is not None:
            ImageChops.difference(ref, light).save(out / f"{pane}-diff.png")
        print(f"{pane}: {out / (pane + '.png')}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
