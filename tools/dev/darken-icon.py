#!/usr/bin/env python3
"""Draw the Dark icon style of a macOS icon that ships only a light one, following what Apple's own dark icons do.

    tools/dev/darken-icon.py IN.png OUT.png            light background: it turns dark, grey glyphs turn light,
                                                       coloured parts keep their colour (Notes, Photos)
    tools/dev/darken-icon.py --outer IN.png OUT.png    the same, but white inside a coloured badge stays white
    tools/dev/darken-icon.py --swap IN.png OUT.png     white glyph on a colour: the background turns dark and the
                                                       glyph takes the colour (Messages, Mail)
"""
import sys

import numpy as np
from PIL import Image


def darken(im: Image.Image, outer: bool = False) -> Image.Image:
    a = np.asarray(im.convert("RGBA")).astype(np.float32) / 255
    rgb, alpha = a[..., :3], a[..., 3:]
    hi, lo = rgb.max(-1, keepdims=True), rgb.min(-1, keepdims=True)
    chroma = hi - lo
    lum = (rgb * np.array([0.2126, 0.7152, 0.0722], np.float32)).sum(-1, keepdims=True)
    neutral = np.clip(1 - (chroma - 0.06) / 0.22, 0, 1)            # 1 = grey, 0 = clearly coloured
    body = alpha > 0.5                                              # the drop shadow outside stays a shadow
    if outer:                                                       # only the greys reached from the icon's edge
        neutral = neutral * reached(neutral[..., 0] > 0.5, alpha[..., 0] > 0.5)[..., None]
    flipped = 0.10 + 0.86 * np.clip(1 - lum, 0, 1) ** 0.85
    tint = np.where(lum > 1e-3, rgb / np.maximum(lum, 1e-3), 1)     # keep a grey's slight cast
    dark = np.clip(flipped * (0.7 + 0.3 * tint), 0, 1)
    out = np.where(body, rgb * (1 - neutral) + dark * neutral, rgb)
    return Image.fromarray((np.concatenate([out, alpha], -1) * 255 + 0.5).astype(np.uint8), "RGBA")


def swap(im: Image.Image) -> Image.Image:
    a = np.asarray(im.convert("RGBA")).astype(np.float32) / 255
    rgb, alpha = a[..., :3], a[..., 3:]
    size = a.shape[0]
    chroma = rgb.max(-1) - rgb.min(-1)
    inner = (alpha[..., 0] > 0.98)
    inner[: size * 13 // 100] = inner[size * 87 // 100:] = False    # past the light rim
    colour = np.zeros((size, 3), np.float32)
    level = np.zeros(size, np.float32)
    for y in range(size):                                          # the background's colour, row by row
        row = inner[y] & (chroma[y] > 0.8 * chroma[inner].max() * 0.6)
        if row.any():
            colour[y], level[y] = np.median(rgb[y][row], 0), np.median(chroma[y][row])
    rows = np.flatnonzero(level)
    y = np.arange(size)
    colour = np.stack([np.interp(y, rows, colour[rows, i]) for i in range(3)], -1)[:, None]
    level = np.interp(y, rows, level[rows])[:, None]
    glyph = np.clip((1 - chroma / np.maximum(level, 1e-3) - 0.08) / 0.8, 0, 1)[..., None]
    ramp = np.linspace(0.19, 0.08, size, dtype=np.float32)[:, None, None]
    out = np.where(alpha > 0.5, ramp * (1 - glyph) + np.clip(colour * 1.08, 0, 1) * glyph, rgb)
    ring = (alpha[..., 0] > 0.5) & ~erode(alpha[..., 0] > 0.5, max(1, size // 256))
    out[ring] = 0.34                                               # the light rim every macOS 27 icon has
    return Image.fromarray((np.concatenate([out, alpha], -1) * 255 + 0.5).astype(np.uint8), "RGBA")


def reached(neutral: np.ndarray, body: np.ndarray) -> np.ndarray:
    """1 for pixels connected to the outside through neutral ones, with a soft edge."""
    k = max(1, neutral.shape[0] // 256)
    open_ = (neutral | ~body)[::k, ::k]
    seen = np.zeros_like(open_)
    seen[0], seen[-1], seen[:, 0], seen[:, -1] = True, True, True, True
    while True:
        grown = seen.copy()
        for d, axis in ((1, 0), (-1, 0), (1, 1), (-1, 1)):
            grown |= np.roll(seen, d, axis)
        grown = (grown & open_) | seen
        if (grown == seen).all():
            break
        seen = grown
    big = Image.fromarray((seen * 255).astype(np.uint8)).resize(neutral.shape[::-1], Image.Resampling.BILINEAR)
    soft = np.asarray(big).astype(np.float32) / 255
    return np.where(neutral & (soft > 0), np.maximum(soft, 0.999 * (soft > 0.3)), soft)


def erode(mask: np.ndarray, r: int) -> np.ndarray:
    out = mask.copy()
    for d in range(1, r + 1):
        for axis in (0, 1):
            out &= np.roll(mask, d, axis) & np.roll(mask, -d, axis)
    return out


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a not in ("--swap", "--outer")]
    if len(args) != 2:
        sys.exit(__doc__)
    source = Image.open(args[0])
    made = swap(source) if "--swap" in sys.argv else darken(source, "--outer" in sys.argv)
    made.save(args[1], optimize=True)
