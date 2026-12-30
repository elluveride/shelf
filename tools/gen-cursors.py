#!/usr/bin/env python3
"""Shelf's own pointers for packages without Apple's files (docs/icons.md): an Xcursor theme, drawn here from nothing but the shapes below.

    gen-cursors.py OUT [--sheet PNG]      OUT/index.theme, OUT/cursors/*  (installed as /usr/share/icons/Shelf)

The owner's theme in ~/.local/share/icons/Shelf comes before it. Dark with a white edge and a soft shadow; `wait` and `progress` turn.
Coordinates are on a grid of 32, which is the theme's size 32. Needs python-pillow."""
from __future__ import annotations

import argparse
import math
import struct
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZES = (24, 32, 48, 64, 96)
SS = 8                       # drawn this much larger
FILL, EDGE = (24, 27, 33), (255, 255, 255)
LINE = 1.35                  # the white edge
FRAMES, DELAY = 12, 70       # ms

ALIASES = {
    "default": "left_ptr arrow top_left_arrow size-bdiag size-fdiag size-hor size-ver wayland-cursor x-cursor",
    "text": "xterm ibeam", "vertical-text": "", "crosshair": "cross tcross cross_reverse diamond_cross", "cell": "plus",
    "pointer": "hand hand1 hand2 pointing_hand pointinghand 9d800788f1b08800ae810202380a0822 e29285e634086352946a0e7090d73106",
    "grab": "openhand", "grabbing": "closedhand dnd-none", "move": "dnd-move 4498f0e0c1937ffe01fd06f973665830 9081237383d90e509aa00f00170e968f fcf21c00b30f7e3f83fe0dfd12e71cff",
    "not-allowed": "no-drop dnd-no-drop forbidden crossed_circle circle 03b6e0fcb3499374a867c041f52298f0",
    "all-scroll": "fleur size_all",
    "ew-resize": "e-resize w-resize size_hor sb_h_double_arrow h_double_arrow left_side right_side 028006030e0e7ebffc7f7070c0600140 14fef782d02440884392942c11205230",
    "ns-resize": "n-resize s-resize size_ver sb_v_double_arrow v_double_arrow double_arrow top_side bottom_side 00008160000006810000408080010102 2870a09082c103050810ffdffffe0204",
    "nwse-resize": "nw-resize se-resize size_fdiag bd_double_arrow top_left_corner bottom_right_corner c7088f0f3e6c8088236ef8e1e3e70000",
    "nesw-resize": "ne-resize sw-resize size_bdiag fd_double_arrow top_right_corner bottom_left_corner fcf1c3c7cd4491d801f1e1c78f100000",
    "col-resize": "split_h", "row-resize": "split_v",
    "copy": "dnd-copy 1081e37283d90000800003c07f3ef6bf 6407b0e94181790501fd1e167b474872 b66166c04f8c3109214a4fbd64a50fc8",
    "alias": "dnd-link link 3085a0e285430894940527032f8b26df 640fb0e74195791501fd1ed57b41487f a2a266d0498c3104214a47bd64ab0fc8",
    "context-menu": "", "help": "question_arrow whats_this left_ptr_help 5c6cd98b3f3ebcb1f9c7f1c204630408 d9ce0ab605698f320427677b458ad60b",
    "progress": "left_ptr_watch half-busy 00000000000000020006000e7e9ffc3f 08e8e1c95fe2fc01f976f1e063a24ccd 3ecb610c1bf2410f44200f48c40d3599",
    "wait": "watch", "zoom-in": "", "zoom-out": "", "up-arrow": "sb_up_arrow center_ptr", "down-arrow": "sb_down_arrow", "left-arrow": "sb_left_arrow",
    "right-arrow": "sb_right_arrow", "right_ptr": "", "pencil": "draft", "color-picker": "",
}


class Pen:
    """White edge, dark shape and coloured badges as separate masks, so that the edge lies under all of the shape"""

    def __init__(self, size: int):
        self.k, self.n = size * SS / 32, size * SS
        self.body, self.extra = Image.new("L", (self.n, self.n)), []

    def _pts(self, pts):
        return [(x * self.k, y * self.k) for x, y in pts]

    def _stroke(self, d, pts, w, closed=False):
        p = self._pts(pts)
        if closed:
            p.append(p[0])
        d.line(p, fill=255, width=max(1, round(w * self.k)))
        r = w * self.k / 2
        for x, y in p:
            d.ellipse((x - r, y - r, x + r, y + r), fill=255)

    def poly(self, pts, round_=0.0, to=None):
        d = ImageDraw.Draw(to or self.body)
        d.polygon(self._pts(pts), fill=255)
        if round_:
            self._stroke(d, pts, round_, True)

    def line(self, pts, w, to=None):
        self._stroke(ImageDraw.Draw(to or self.body), pts, w)

    def ring(self, x, y, r, w, a0=0, a1=360, to=None):
        n = max(8, int(abs(a1 - a0) / 4))
        self.line([(x + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), y + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)], w, to)

    def disc(self, x, y, r, to=None):
        ImageDraw.Draw(to or self.body).ellipse([v * self.k for v in (x - r, y - r, x + r, y + r)], fill=255)

    def layer(self, colour):
        """a mask painted over everything in that colour"""
        m = Image.new("L", (self.n, self.n))
        self.extra.append((m, colour))
        return m

    def turned(self, angle):
        self.body = self.body.rotate(angle, Image.Resampling.BICUBIC, center=(16 * self.k, 16 * self.k))

    def done(self) -> Image.Image:
        size = self.n // SS
        shape = self.body
        for m, _ in self.extra:
            shape = ImageChops.lighter(shape, m)
        edge = shape.filter(ImageFilter.GaussianBlur(LINE * self.k / 2)).point(lambda v: min(255, int(v * 11)) if v > 5 else 0)
        edge = ImageChops.lighter(edge, shape)
        shadow = ImageChops.offset(edge, 0, round(0.9 * self.k)).filter(ImageFilter.GaussianBlur(1.0 * self.k)).point(lambda v: v * 34 // 100)
        im = Image.new("RGBA", (self.n, self.n), (0, 0, 0, 0))
        for mask, colour in ((shadow, (0, 0, 0)), (edge, EDGE), (self.body, FILL), *self.extra):
            im.alpha_composite(Image.merge("RGBA", (*(Image.new("L", mask.size, c) for c in colour), mask)))
        return im.convert("RGBa").resize((size, size), Image.Resampling.BOX).convert("RGBA")


GREEN, BLUE, RED, WHITE = (52, 162, 96), (58, 124, 226), (222, 82, 72), (255, 255, 255)


def arrow(p: Pen, dx=0.0, dy=0.0, k=1.0):   # a kite, no tail
    p.poly([(4.6 + dx, 3.8 + dy), (4.6 + 3.7 * k + dx, 3.8 + 20.2 * k + dy), (4.6 + 8.6 * k + dx, 3.8 + 11.9 * k + dy), (4.6 + 18.2 * k + dx, 3.8 + 9.4 * k + dy)], 2.2)


def badge(p: Pen, colour):
    p.disc(23, 23, 6.2, p.layer(colour))
    return p.layer(WHITE)


def head(p: Pen, x, y, angle, s=4.6):
    a = math.radians(angle)
    c, n = math.cos(a), math.sin(a)
    p.poly([(x + c * s - n * o, y + n * s + c * o) if t else (x - n * o, y + n * 0 + c * o) for t, o in ((0, -s), (1, 0), (0, s))], 1.0)


def double(p: Pen, angle, bar=False):
    a = math.radians(angle)
    c, n = math.cos(a), math.sin(a)
    gap = 5.2 if bar else 0
    for s in (1, -1):
        p.line([(16 + s * c * gap, 16 + s * n * gap), (16 + s * c * 8, 16 + s * n * 8)], 2.6)
        head(p, 16 + s * c * 8, 16 + s * n * 8, angle + (0 if s > 0 else 180))
    if bar:
        p.line([(16 - n * 8.5, 16 + c * 8.5), (16 + n * 8.5, 16 - c * 8.5)], 2.4)


def single(p: Pen, angle):
    a = math.radians(angle)
    c, n = math.cos(a), math.sin(a)
    p.line([(16 - c * 9, 16 - n * 9), (16 + c * 5, 16 + n * 5)], 3)
    head(p, 16 + c * 4.6, 16 + n * 4.6, angle, 6)


def hand(p: Pen, fingers, palm, thumb):
    for x, top in fingers:
        p.line([(x, top), (x, 19)], 3.5)
    p.poly(palm, 3.2)
    p.line(thumb, 3.5)
    lines = p.layer(WHITE)
    for (x, top), (x2, top2) in zip(fingers, fingers[1:]):      # between the fingers
        m = (x + x2) / 2
        p.line([(m, max(top, top2) + 1.4), (m, 17.4)], 0.65, lines)


PALM = [(11.3, 18), (22.4, 18), (22.4, 22), (20.6, 27.2), (13.2, 27.2), (9.8, 22.6)]


def shape(name: str, p: Pen, turn: float):
    if name == "default":
        arrow(p)
    elif name == "right_ptr":
        arrow(p)
        p.body = p.body.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    elif name in ("text", "vertical-text"):
        p.line([(16, 7.6), (16, 24.4)], 1.9)
        for y, s in ((6.2, 1), (25.8, -1)):
            p.line([(12.4, y), (14.4, y + 0.2 * s), (16, y + 1.6 * s), (17.6, y + 0.2 * s), (19.6, y)], 1.9)
        if name == "vertical-text":
            p.turned(90)
    elif name == "pointer":
        hand(p, [(11.6, 6.2), (15.2, 13.2), (18.8, 13.8), (22.2, 15)], PALM, [(11.4, 22.4), (7.4, 18.0)])
    elif name == "grab":
        hand(p, [(11.6, 9.2), (15.2, 7.2), (18.8, 7.8), (22.2, 10.4)], PALM, [(11.4, 22.4), (6.8, 16.8)])
    elif name in ("grabbing", "move"):
        hand(p, [(11.6, 14.4), (15.2, 13.4), (18.8, 13.6), (22.2, 14.8)], PALM, [(11.4, 21.8), (8.8, 18.8)])
    elif name == "not-allowed":
        m = p.layer(RED)
        p.ring(16, 16, 8.6, 3.1, to=m)
        p.line([(10, 10), (22, 22)], 3.1, m)
    elif name == "crosshair":
        for a, b in (((16, 5), (16, 13)), ((16, 19), (16, 27)), ((5, 16), (13, 16)), ((19, 16), (27, 16))):
            p.line([a, b], 1.7)
        p.disc(16, 16, 0.9)
    elif name == "cell":
        p.line([(16, 8), (16, 24)], 4.2)
        p.line([(8, 16), (24, 16)], 4.2)
    elif name == "all-scroll":
        p.disc(16, 16, 2.4)
        for a in (0, 90, 180, 270):
            head(p, 16 + 7.2 * math.cos(math.radians(a)), 16 + 7.2 * math.sin(math.radians(a)), a, 4)
    elif name.endswith("-resize"):
        double(p, {"ew": 0, "ns": 90, "nwse": 45, "nesw": -45, "col": 0, "row": 90}[name[:-7]], name[:3] in ("col", "row"))
    elif name.endswith("-arrow"):
        single(p, {"up": -90, "down": 90, "left": 180, "right": 0}[name[:-6]])
    elif name == "copy":
        arrow(p, 0, 0, 0.86)
        m = badge(p, GREEN)
        p.line([(23, 19.8), (23, 26.2)], 1.7, m)
        p.line([(19.8, 23), (26.2, 23)], 1.7, m)
    elif name == "alias":
        arrow(p, 0, 0, 0.86)
        m = badge(p, BLUE)
        p.line([(20.6, 25.6), (20.8, 23.2), (22.4, 21.9), (25, 21.7)], 1.6, m)
        p.line([(23.4, 19.7), (25.6, 21.7), (23.6, 23.8)], 1.5, m)
    elif name == "context-menu":
        arrow(p, 0, 0, 0.86)
        p.poly([(18.6, 17.2), (27.4, 17.2), (27.4, 28), (18.6, 28)], 1.6)
        m = p.layer(WHITE)
        for y in (19, 22.6, 26.2):
            p.line([(19.8, y), (26.2, y)], 1.2, m)
    elif name == "help":
        arrow(p, 0, 0, 0.86)
        m = badge(p, BLUE)
        p.line([(21.2, 21.4), (21.6, 20.2), (23, 19.6), (24.5, 20.3), (24.7, 21.6), (23.2, 22.9), (23, 23.9)], 1.5, m)
        p.disc(23, 26.3, 0.95, m)
    elif name == "progress":
        arrow(p, 0, 0, 0.86)
        spinner(p, 23.6, 22.8, 4.6, 2.0, turn)
    elif name == "wait":
        spinner(p, 16, 16, 8.6, 3.2, turn)
    elif name in ("zoom-in", "zoom-out"):
        p.ring(14, 14, 7.6, 2.6)
        p.line([(19.8, 19.8), (26, 26)], 3.4)
        p.line([(11, 14), (17, 14)], 1.9)
        if name == "zoom-in":
            p.line([(14, 11), (14, 17)], 1.9)
    elif name == "pencil":
        p.poly([(5, 27), (6.4, 21.4), (21.4, 6.4), (25.6, 10.6), (10.6, 25.6)], 1.8)
        p.line([(18.8, 9.4), (22.6, 13.2)], 0.9, p.layer(WHITE))
    elif name == "color-picker":
        p.line([(6, 26), (17, 15)], 3.6)
        p.line([(14.4, 12.4), (19.6, 17.6)], 2.8)
        p.line([(19, 13), (23.4, 8.6)], 5.6)


def spinner(p: Pen, x, y, r, w, turn):
    """a ring with a brighter part that goes round"""
    p.ring(x, y, r, w)
    p.ring(x, y, r, w * 0.62, turn * 360 - 90, turn * 360 + 20, p.layer((110, 178, 255)))


HOT = {"default": (4.2, 3.2), "right_ptr": (27.8, 3.2), "pointer": (11.6, 4.6), "copy": (4.2, 3.2), "alias": (4.2, 3.2), "context-menu": (4.2, 3.2),
       "help": (4.2, 3.2), "progress": (4.2, 3.2), "zoom-in": (14, 14), "zoom-out": (14, 14), "pencil": (4.6, 27.4), "color-picker": (4.6, 27.4),
       "up-arrow": (16, 5), "down-arrow": (16, 27), "left-arrow": (5, 16), "right-arrow": (27, 16)}


def frames(name):
    return FRAMES if name in ("wait", "progress") else 1


def draw(name: str, size: int, frame: int = 0) -> Image.Image:
    p = Pen(size)
    shape(name, p, frame / FRAMES)
    return p.done()


def xcursor(name: str) -> bytes:
    """The file format of libXcursor: a table of contents, then one picture per size and frame, premultiplied ARGB"""
    images = []
    for size in SIZES:
        x, y = (min(size - 1, int(v * size / 32)) for v in HOT.get(name, (16, 16)))
        for f in range(frames(name)):
            r, g, b, a = draw(name, size, f).convert("RGBa").split()
            data = Image.merge("RGBA", (b, g, r, a)).tobytes()
            images.append((size, struct.pack("<9I", 36, 0xFFFD0002, size, 1, size, size, x, y, DELAY if frames(name) > 1 else 0) + data))
    at, toc = 16 + 12 * len(images), b""
    for size, data in images:
        toc += struct.pack("<3I", 0xFFFD0002, size, at)
        at += len(data)
    return b"Xcur" + struct.pack("<3I", 16, 0x10000, len(images)) + toc + b"".join(d for _, d in images)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("out", type=Path)
    ap.add_argument("--sheet", type=Path, help="all of them in one picture, to look at")
    a = ap.parse_args()
    folder = a.out / "cursors"
    folder.mkdir(parents=True, exist_ok=True)
    text = "[Icon Theme]\nName=Shelf\nInherits=breeze_cursors\n"
    (a.out / "index.theme").write_text(text)
    (a.out / "cursor.theme").write_text(text)
    for name, others in ALIASES.items():
        (folder / name).write_bytes(xcursor(name))
        for other in others.split():
            link = folder / other
            link.unlink(missing_ok=True)
            link.symlink_to(name)
    if a.sheet:
        im = Image.new("RGB", (10 * 110, 4 * 110), "#e8ebf0")
        ImageDraw.Draw(im).rectangle((0, 220, 1100, 440), fill="#2a2d33")
        for i, name in enumerate(ALIASES):
            for j, size in enumerate((64, 32)):
                pic = draw(name, size, 3 if frames(name) > 1 else 0)
                im.paste(pic, (i % 10 * 110 + 4 + j * 68, i // 10 * 110 + 20), pic)
        im.save(a.sheet)
    print(f"{len(ALIASES)} pointers in {folder}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
