#!/usr/bin/env python3
"""Generate FOSS placeholder assets until the owner's Apple asset pack supplies the real ones (IDEA.md 4.1).

Everything here is drawn procedurally by this script (no Apple pixels), so the output is ours.
Output: $SHELF_PLACEHOLDERS or ~/.local/share/shelf/placeholders/
    wallpapers/golden-gate-placeholder-{light,dark}.png   ribbon wallpaper in the Golden Gate palette
    icons/<name>.png                                       1024 px squircle app icons (n=5, 824 px body)
    sounds/<id>.oga                                        short synthetic tones (needs ffmpeg)
Needs python-pillow + python-numpy.
"""
from __future__ import annotations

import argparse
import math
import os
import shutil
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from functools import cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = Path(os.environ.get("SHELF_PLACEHOLDERS", Path.home() / ".local/share/shelf/placeholders"))
FONT_DIR = Path(os.environ.get("SHELF_FONT_DIR", Path.home() / ".local/share/fonts/shelf"))


# ------------------------------------------------------------------ wallpaper
def _smooth(x):
    return x * x * (3 - 2 * x)


def wallpaper(w: int, h: int, dark: bool) -> Image.Image:
    """Golden Gate-like flowing ribbons: warm gold/beige upper left, slate/lavender lower right."""
    # one row and one column, not two whole pictures: and 32-bit numbers: this runs at a first login, perhaps in 3 GB
    u, v = np.arange(w, dtype=np.float32)[None, :] / w, np.arange(h, dtype=np.float32)[:, None] / h
    # base: diagonal blend gold -> brown -> slate -> pale steel
    d = np.clip(0.55 * u + 0.75 * v - 0.1, 0, 1)
    stops = ([(0.00, (226, 205, 170)), (0.30, (150, 112, 78)), (0.55, (112, 94, 96)),
              (0.78, (92, 90, 120)), (1.00, (176, 182, 200))] if not dark else
             [(0.00, (120, 96, 66)), (0.30, (64, 46, 34)), (0.55, (44, 38, 46)),
              (0.78, (34, 34, 52)), (1.00, (70, 74, 96))])
    img = np.zeros((h, w, 3), np.float32)
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        m = (d >= p0) & (d <= p1)
        t = _smooth(np.clip((d - p0) / (p1 - p0), 0, 1))[..., None]
        img = np.where(m[..., None], np.array(c0, np.float32) * (1 - t) + np.array(c1, np.float32) * t, img)

    # ribbons: S-curves sweeping bottom-left -> top-right, each with a soft shaded body and a bright rim
    # (centre u, centre v, amplitude, steepness, width): edge v(u) = c_v - amp * tanh((u - c_u) / s)
    # -> S-shaped sweeps rising from lower left to upper right, like the Golden Gate ribbons.
    ribbons = [(0.18, 0.70, 0.55, 0.16, 0.060), (0.38, 0.78, 0.60, 0.20, 0.050),
               (0.62, 0.86, 0.62, 0.24, 0.045), (0.86, 0.96, 0.62, 0.30, 0.040)]
    for cu, cv, amp, steep, width in ribbons:
        edge = cv - amp * np.tanh((u - cu) / steep)
        slope = amp / steep * (1 - np.tanh((u - cu) / steep) ** 2)
        t = np.clip(0.5 + 0.5 * np.tanh((u - cu) / steep), 0, 1)
        dist = (v - edge) / np.sqrt(1 + (slope * h / w) ** 2)  # perpendicular-ish distance, >0 below the edge
        body = np.exp(-np.clip(dist, 0, None) / width) * (dist > 0)
        rim = np.exp(-(dist / (0.0035 + 0.004 * t)) ** 2)
        shade = 1 - 0.28 * body
        img = img * shade[..., None]
        img = img + (255 - img) * (0.75 * rim * (0.6 + 0.4 * (1 - t)))[..., None]
        glow = np.exp(-np.clip(-dist, 0, None) / (width * 2.2)) * (dist < 0)
        img = img + (255 - img) * (0.12 * glow)[..., None]

    rng = np.random.default_rng(27)
    img += rng.standard_normal(img.shape, np.float32) * 1.2  # dither against banding
    out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB")
    return out.filter(ImageFilter.GaussianBlur(1.2))


# ------------------------------------------------------------------ icons
@cache
def squircle_mask(size: int, body: int, n: float = 5.0) -> Image.Image:
    """Superellipse |x|^n + |y|^n <= 1 at 4x supersampling (IDEA.md 4.3: n=5, 824 body on 1024)."""
    ss = 4
    s = size * ss
    r = body * ss / 2
    a = np.abs((np.arange(s, dtype=np.float32) - s / 2) / r) ** n
    inside = a[:, None] + a[None, :] <= 1
    return Image.fromarray((inside * 255).astype(np.uint8), "L").resize((size, size), Image.Resampling.LANCZOS)


def vgrad(size, top, bottom):
    t = np.linspace(0, 1, size, dtype=np.float32)[:, None, None]
    a = np.array(top, np.float32)[None, None]
    b = np.array(bottom, np.float32)[None, None]
    arr = np.repeat(a * (1 - t) + b * t, size, axis=1)
    return Image.fromarray(arr.astype(np.uint8), "RGB")


def font(size, mono=False, bold=True):
    names = (["SF-Mono-Bold.otf", "SF-Mono-Semibold.otf"] if mono else
             ["SF-Pro-Display-Bold.otf", "SF-Pro-Text-Bold.otf"] if bold else ["SF-Pro-Display-Regular.otf"])
    for n in names:
        p = FONT_DIR / n
        if p.exists():
            return ImageFont.truetype(str(p), size)
    for fallback in ("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSansMono-Bold.ttf"):
        if Path(fallback).exists():
            return ImageFont.truetype(fallback, size)
    return ImageFont.load_default(size)   # the one in Pillow; without a size it is 10 px, and the icon looked empty


S, B = 1024, 824
O = (S - B) // 2  # body origin


def gear(d: ImageDraw.ImageDraw, cx, cy, r, teeth, fill):
    pts = []
    for i in range(teeth * 2):
        a = math.pi * i / teeth
        rr = r if i % 2 == 0 else r * 0.82
        for k in (-0.35, 0.35):
            pts.append((cx + rr * math.cos(a + k * math.pi / teeth), cy + rr * math.sin(a + k * math.pi / teeth)))
    d.polygon(pts, fill=fill)


def draw_icon(name: str) -> Image.Image:
    spec = ICONS[name]
    base = vgrad(S, *spec["grad"]).convert("RGBA")
    d = ImageDraw.Draw(base)
    spec["glyph"](d)
    # subtle top sheen + inner edge, like the Liquid Glass icon look
    sheen = Image.new("RGBA", (S, S))
    sd = ImageDraw.Draw(sheen)
    sd.ellipse((O - 200, O - 520, O + B + 200, O + B * 0.42), fill=(255, 255, 255, 34))
    base = Image.alpha_composite(base, sheen)
    mask = squircle_mask(S, B)
    out = Image.new("RGBA", (S, S))
    out.paste(base, (0, 0), mask)
    # 1 px-ish light rim
    rim = squircle_mask(S, B).filter(ImageFilter.FIND_EDGES).point(lambda p: min(255, p * 2))
    out.paste(Image.new("RGBA", (S, S), (255, 255, 255, 70)), (0, 0), rim)
    # soft drop shadow under the body
    sh = Image.new("RGBA", (S, S))
    sh.paste(Image.new("RGBA", (S, S), (0, 0, 0, 90)), (0, 14), mask)
    sh = sh.filter(ImageFilter.GaussianBlur(18))
    return Image.alpha_composite(sh, out)


def _finder(d):
    d.rectangle((O + B // 2, O, O + B, O + B), fill=(236, 244, 255))
    d.polygon([(O + B // 2 - 40, O), (O + B // 2 + 40, O), (O + B // 2 - 10, O + B * 0.55),
               (O + B // 2 + 40, O + B * 0.55), (O + B // 2 + 10, O + B), (O + B // 2 - 40, O + B)], fill=(28, 140, 245))
    for ex in (O + B * 0.30, O + B * 0.70):
        d.rounded_rectangle((ex - 22, O + B * 0.28, ex + 22, O + B * 0.43), 22, fill=(20, 28, 40))
    d.arc((O + B * 0.2, O + B * 0.42, O + B * 0.8, O + B * 0.78), 25, 155, fill=(20, 28, 40), width=34)


def _settings(d):
    gear(d, S / 2, S / 2, 300, 18, (60, 62, 68))
    d.ellipse((S / 2 - 230, S / 2 - 230, S / 2 + 230, S / 2 + 230), fill=(152, 156, 164))
    gear(d, S / 2, S / 2, 150, 10, (60, 62, 68))
    d.ellipse((S / 2 - 70, S / 2 - 70, S / 2 + 70, S / 2 + 70), fill=(152, 156, 164))


def _terminal(d):
    d.text((O + 110, O + 150), ">_", font=font(300, mono=True), fill=(235, 235, 235))


def _calculator(d):
    for r in range(4):
        for c in range(4):
            col = (255, 159, 10) if c == 3 else (90, 90, 96) if r else (160, 160, 166)
            x, y = O + 90 + c * 170, O + 90 + r * 170
            d.ellipse((x, y, x + 135, y + 135), fill=col)


def _appstore(d):
    d.text((S / 2, S / 2 + 10), "A", font=font(560), fill="white", anchor="mm")


def _preview(d):
    d.rounded_rectangle((O + 150, O + 110, O + B - 150, O + B - 110), 30, fill=(250, 250, 252))
    d.rectangle((O + 200, O + 190, O + B - 200, O + 480), fill=(110, 170, 230))
    d.polygon([(O + 200, O + 480), (O + 360, O + 330), (O + 520, O + 480)], fill=(70, 140, 70))


def _activity(d):
    pts = [(O + 90 + i * 64, S / 2 + 160 * math.sin(i * 0.9) * (0.4 + (i % 3) * 0.3)) for i in range(11)]
    d.line(pts, fill=(90, 230, 120), width=34, joint="curve")


def _folder(d, arrow=False):
    d.rounded_rectangle((O + 80, O + 190, O + 380, O + 320), 40, fill=(70, 160, 230))
    d.rounded_rectangle((O + 80, O + 250, O + B - 80, O + B - 160), 50, fill=(96, 184, 246))
    if arrow:
        d.line([(S / 2, O + 330), (S / 2, O + 560)], fill="white", width=48)
        d.polygon([(S / 2 - 110, O + 470), (S / 2 + 110, O + 470), (S / 2, O + 600)], fill="white")


def _apps(d):
    cols = [(255, 69, 58), (255, 159, 10), (52, 199, 89), (10, 132, 255), (191, 90, 242), (255, 55, 95),
            (100, 210, 255), (255, 214, 10), (172, 142, 104)]
    for i, col in enumerate(cols):
        r, c = divmod(i, 3)
        x, y = O + 135 + c * 200, O + 135 + r * 200
        d.rounded_rectangle((x, y, x + 150, y + 150), 40, fill=col)


def _trash(d, full=False):
    d.rounded_rectangle((O + 200, O + 170, O + B - 200, O + 230), 20, fill=(200, 204, 210))
    d.polygon([(O + 230, O + 250), (O + B - 230, O + 250), (O + B - 270, O + B - 120), (O + 270, O + B - 120)],
              fill=(214, 218, 224))
    for i in range(5):
        x = O + 300 + i * 56
        d.line([(x, O + 300), (x + (i - 2) * 6, O + B - 170)], fill=(170, 175, 182), width=10)
    if full:
        d.ellipse((O + 260, O + 120, O + 420, O + 260), fill=(250, 250, 250))
        d.ellipse((O + 380, O + 90, O + 560, O + 250), fill=(236, 236, 240))


def _textedit(d):
    d.rounded_rectangle((O + 170, O + 100, O + B - 170, O + B - 100), 24, fill=(252, 252, 250))
    for i in range(6):
        d.line([(O + 230, O + 220 + i * 80), (O + B - 230 - (i % 2) * 90, O + 220 + i * 80)], fill=(150, 150, 150), width=18)


def _jarvis(d):
    for i in range(40, 0, -1):
        r = i * 9
        a = int(255 * (1 - i / 40) ** 0.6)
        d.ellipse((S / 2 - r, S / 2 - r, S / 2 + r, S / 2 + r), fill=(80 + a // 3, 120 + a // 2, 255, 255))


def _screenshot(d):
    for (x, y) in ((O + 140, O + 140), (O + B - 300, O + B - 300)):
        d.rectangle((x, y, x + 160, y + 26), fill="white")
    d.rectangle((O + 140, O + 140, O + 166, O + 300), fill="white")
    d.rectangle((O + B - 166, O + B - 300, O + B - 140, O + B - 140), fill="white")
    d.ellipse((S / 2 - 110, S / 2 - 110, S / 2 + 110, S / 2 + 110), outline="white", width=30)


ICONS = {
    "finder": {"grad": ((96, 186, 255), (16, 110, 230)), "glyph": _finder},
    "system-settings": {"grad": ((176, 180, 188), (120, 124, 132)), "glyph": _settings},
    "terminal": {"grad": ((60, 60, 64), (22, 22, 24)), "glyph": _terminal},
    "calculator": {"grad": ((70, 70, 74), (40, 40, 44)), "glyph": _calculator},
    "app-store": {"grad": ((60, 170, 255), (10, 100, 240)), "glyph": _appstore},
    "preview": {"grad": ((235, 238, 244), (200, 206, 216)), "glyph": _preview},
    "activity-monitor": {"grad": ((50, 52, 56), (20, 22, 24)), "glyph": _activity},
    "folder": {"grad": ((250, 250, 252), (250, 250, 252)), "glyph": _folder},
    "downloads-stack": {"grad": ((250, 250, 252), (250, 250, 252)), "glyph": lambda d: _folder(d, True)},
    "apps": {"grad": ((250, 250, 252), (228, 230, 236)), "glyph": _apps},
    "trash-empty": {"grad": ((246, 247, 250), (226, 229, 234)), "glyph": _trash},
    "trash-full": {"grad": ((246, 247, 250), (226, 229, 234)), "glyph": lambda d: _trash(d, True)},
    "textedit": {"grad": ((250, 248, 240), (232, 226, 210)), "glyph": _textedit},
    "jarvis": {"grad": ((20, 20, 40), (40, 20, 70)), "glyph": _jarvis},
    "screenshot": {"grad": ((120, 120, 130), (70, 70, 80)), "glyph": _screenshot},
}

SOUNDS = {  # id -> ffmpeg lavfi tone spec
    "alert": "sine=f=880:d=0.12,afade=t=out:st=0.05:d=0.07",
    "screenshot": "anoisesrc=d=0.09:c=pink:a=0.4,afade=t=out:st=0.03:d=0.06",
    "volume-tick": "sine=f=1400:d=0.03,afade=t=out:st=0.01:d=0.02",
    "notification": "sine=f=660:d=0.18,afade=t=out:st=0.08:d=0.1",
    "trash": "anoisesrc=d=0.25:c=brown:a=0.5,afade=t=out:st=0.05:d=0.2",
}


def _save(im, p):   # whole or not at all: a full disk must not leave half a wallpaper that nobody draws again
    part = p.with_name(p.name + ".part")
    try:
        im.save(part, "PNG", compress_level=1)   # the default takes three times as long to save a tenth
        os.replace(part, p)
    finally:
        part.unlink(missing_ok=True)
    return p


def _wallpaper(p, w, h, dark):
    return _save(wallpaper(w, h, dark), p)


def _icon(p, name):
    return _save(draw_icon(name), p)


def _sound(p, spec):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", spec, "-c:a", "libvorbis", str(p)], check=True)
    return p


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", type=Path, default=OUT)
    ap.add_argument("--size", default="2560x1600")
    ap.add_argument("--only", choices=["wallpapers", "icons", "sounds"])
    a = ap.parse_args(argv)
    w, h = map(int, a.size.split("x"))
    first, wallpapers = [], []
    if a.only in (None, "icons"):
        (a.out / "icons").mkdir(parents=True, exist_ok=True)
        first += [(_icon, a.out / "icons" / f"{name}.png", name) for name in ICONS]
    if a.only in (None, "sounds") and shutil.which("ffmpeg"):
        (a.out / "sounds").mkdir(parents=True, exist_ok=True)
        first += [(_sound, a.out / "sounds" / f"{sid}.oga", spec) for sid, spec in SOUNDS.items()]
    if a.only in (None, "wallpapers"):
        (a.out / "wallpapers").mkdir(parents=True, exist_ok=True)
        wallpapers += [(_wallpaper, a.out / "wallpapers" / f"golden-gate-placeholder-{'dark' if dark else 'light'}.png", w, h, dark) for dark in (False, True)]
    # Somebody may be waiting for his first login, perhaps on a small computer: few at a time, because each one holds up to 0.35 GB.
    # The wallpapers come last: shelf-firstrun draws everything again until they are there, so a login that was cut short is made up for.
    failed = 0
    with ProcessPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
        for jobs in (first, wallpapers):
            for done in [pool.submit(*job) for job in jobs]:
                try:
                    print(done.result())
                except (OSError, subprocess.CalledProcessError) as e:
                    failed = 1
                    print(e, file=sys.stderr)
    return failed


if __name__ == "__main__":
    raise SystemExit(main())
