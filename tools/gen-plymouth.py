#!/usr/bin/env python3
"""Generate the Shelf Plymouth images (IDEA.md 5.9). Usage: gen-plymouth.py OUTDIR

Everything here is drawn from scratch: the logo is Shelf's mark (shelfkit/symbols/shelf.mark.svg), never Apple's.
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


def mark(size, colour=(255, 255, 255, 255)):
    """A ball and a block on a shelf, the measures of shelf.mark.svg (24 wide)"""
    im = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    u = size * SS / 24
    d.ellipse([v * u for v in (3, 7.3, 11.2, 15.5)], fill=colour)
    d.rounded_rectangle([v * u for v in (12.8, 5.7, 19.7, 15.5)], 1.6 * u, fill=colour)
    d.rounded_rectangle([v * u for v in (1.8, 17.5, 22.2, 20.6)], 1.55 * u, fill=colour)
    return im.resize((size, size), Image.LANCZOS)


def main(outdir: str) -> int:
    o = Path(outdir)
    o.mkdir(parents=True, exist_ok=True)
    mark(256).save(o / "logo.png")
    rounded(64, 8, 4, (255, 255, 255, 64), o / "track.png")     # scaled at runtime; radius stays a capsule
    rounded(64, 8, 4, (255, 255, 255, 255), o / "fill.png")
    rounded(380, 60, 30, (255, 255, 255, 52), o / "pill.png")
    rounded(28, 28, 14, (255, 255, 255, 255), o / "bullet.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1]))
