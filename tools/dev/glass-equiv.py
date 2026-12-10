#!/usr/bin/env python3
"""Pixel comparison of two sets of glass captures (e.g. glass-bench.sh output before/after an effect change).

    glass-equiv.py BEFORE_DIR AFTER_DIR [OUT_DIR] [--ignore x,y,w,h ...]

For every <name>.png present in both dirs prints the max / mean channel difference and the share of pixels that
differ by more than 2 and 8 levels; OUT_DIR gets <name>-diff.png (difference x8, ignored rects grey) and
<name>-pair.png (before above after). --ignore masks regions that legitimately change between runs, like the menu
bar clock. Exit status 1 when any image has pixels off by more than --tolerance (default 8).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("before", type=Path)
    ap.add_argument("after", type=Path)
    ap.add_argument("out", type=Path, nargs="?")
    ap.add_argument("--ignore", action="append", default=[], help="x,y,w,h in pixels (repeatable)")
    ap.add_argument("--tolerance", type=int, default=8)
    a = ap.parse_args(argv)
    rects = [tuple(int(v) for v in r.split(",")) for r in a.ignore]
    if a.out:
        a.out.mkdir(parents=True, exist_ok=True)
    bad = 0
    names = sorted(p.name for p in a.before.glob("*.png") if (a.after / p.name).exists())
    if not names:
        print("no common captures", file=sys.stderr)
        return 2
    for name in names:
        b = Image.open(a.before / name).convert("RGB")
        f = Image.open(a.after / name).convert("RGB")
        if b.size != f.size:
            print(f"{name}: size differs {b.size} vs {f.size}")
            bad += 1
            continue
        for x, y, w, h in rects:
            grey = Image.new("RGB", (w, h), (128, 128, 128))
            b.paste(grey, (x, y))
            f.paste(grey, (x, y))
        d = ImageChops.difference(b, f).convert("L")  # luminance of the per-channel difference
        hist = d.histogram()
        n = b.width * b.height
        mx = max(i for i, c in enumerate(hist) if c) if any(hist) else 0
        mean = sum(i * c for i, c in enumerate(hist)) / n
        over2 = sum(hist[3:]) / n * 100
        over8 = sum(hist[a.tolerance + 1:]) / n * 100
        print(f"{name}: max {mx}  mean {mean:.3f}  >2: {over2:.3f}%  >{a.tolerance}: {over8:.3f}%")
        bad += over8 > 0
        if a.out:
            d.point(lambda v: min(255, v * 8)).save(a.out / name.replace(".png", "-diff.png"))
            pair = Image.new("RGB", (b.width, b.height * 2 + 4), (60, 60, 64))
            pair.paste(b, (0, 0))
            pair.paste(f, (0, b.height + 4))
            ImageDraw.Draw(pair).text((8, 4), "before", fill=(255, 0, 0))
            ImageDraw.Draw(pair).text((8, b.height + 8), "after", fill=(255, 0, 0))
            pair.save(a.out / name.replace(".png", "-pair.png"))
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
