#!/usr/bin/env python3
"""Contrast of labels on the Android app's glass: phone-glass.py CAPTURE... , pictures of GlassActivity (android/app/src/debug) named <ground>-light.png or
<ground>-dark.png, 1080 pixels wide. Looks at the glass beside the labels and sets the worst pixel against the label's colour. Exit 1 below 4.5:1."""
import subprocess
import sys
from pathlib import Path

WIDTH = 1080
# free glass beside a label: name, (x, y, width, height), the label's colour in the light and in the dark with its opacity
PLACES = [("button", (140, 445, 200, 65), ((0, 0, 0), 0.85), ((255, 255, 255), 0.85)), ("stands out", (140, 630, 180, 55), ((255, 255, 255), 1), ((255, 255, 255), 1)),
          ("sheet", (120, 1060, 840, 40), ((0, 0, 0), 0.85), ((255, 255, 255), 0.85)), ("tab bar", (650, 2110, 80, 90), ((0, 0, 0), 0.85), ((255, 255, 255), 0.85)),
          ("chosen tab", (120, 2120, 60, 90), ((0, 0x54, 0xbc), 1), ((0x7c, 0xbb, 0xff), 1))]


def light(c):
    return sum(k * ((v / 255 / 12.92) if v <= 10 else ((v / 255 + 0.055) / 1.055) ** 2.4) for k, v in zip((0.2126, 0.7152, 0.0722), c))


def contrast(ink, alpha, ground):
    a, b = light([i * alpha + g * (1 - alpha) for i, g in zip(ink, ground)]), light(ground)
    return (max(a, b) + 0.05) / (min(a, b) + 0.05)


def main():
    worst = 99
    for name in sys.argv[1:]:
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", name, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], check=True, capture_output=True).stdout
        out = []
        for place, (x, y, w, h), *inks in PLACES:
            ink, alpha = inks["-dark" in Path(name).name]
            least = min(contrast(ink, alpha, raw[i:i + 3]) for yy in range(y, y + h, 3) for xx in range(x, x + w, 3) for i in [(yy * WIDTH + xx) * 3])
            worst = min(worst, least)
            out.append(f"{place} {least:.1f}")
        print(f"{Path(name).stem:14} " + "  ".join(out))
    print(f"RESULT {'ok' if worst >= 4.5 else 'FAIL'}: the worst is {worst:.2f}:1")
    return worst < 4.5


if __name__ == "__main__":
    sys.exit(main())
