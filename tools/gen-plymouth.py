#!/usr/bin/env python3
"""Generate the Shelf Plymouth images (IDEA.md 5.9). Usage: gen-plymouth.py OUTDIR

Everything here is drawn from scratch (FOSS placeholder): the logo is a neutral stacked-shelves mark, never Apple's.
The owner's pack logo goes in /usr/share/plymouth/themes/shelf/pack-logo.png and wins when present.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SS = 4  # supersample for smooth edges


def rounded(w, h, r, fill, out):
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), r * SS, fill=fill)
    im.resize((w, h), Image.LANCZOS).save(out)


def logo(out, size=256):
    # three stacked rounded bars, slightly narrowing upward: a "shelf" mark
    im = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    s = size * SS
    bar_h = s * 0.14
    for i, (inset, y) in enumerate(((0.20, 0.66), (0.26, 0.43), (0.32, 0.20))):
        d.rounded_rectangle((s * inset, s * y, s * (1 - inset), s * y + bar_h), bar_h / 2, fill=(255, 255, 255, 255))
    im.resize((size, size), Image.LANCZOS).save(out)


def main(outdir: str) -> int:
    o = Path(outdir)
    o.mkdir(parents=True, exist_ok=True)
    logo(o / "logo.png")
    rounded(64, 8, 4, (255, 255, 255, 64), o / "track.png")     # scaled at runtime; radius stays a capsule
    rounded(64, 8, 4, (255, 255, 255, 255), o / "fill.png")
    rounded(380, 60, 30, (255, 255, 255, 52), o / "pill.png")
    rounded(28, 28, 14, (255, 255, 255, 255), o / "bullet.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1]))
