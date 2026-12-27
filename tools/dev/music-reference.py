#!/usr/bin/env python3
"""Music's window beside Apple's picture of it, in numbers.

  music-reference.py <capture.png> [--window X,Y] [--side-by-side out.png]

The capture shows Music at twice the size, light, window 1123 x 713, page "Albums", nothing playing, its corner at pixel X,Y
(default 200,80). In a nested session: `kscreen-doctor output.1.scale.2`, then the window to 100,40 with that size. Reference:
design/reference-pack/web/27/27-Golden-Gate-Music.png (Apple's, not in every checkout); what it says is written down in
SPEC-music.md there. Prints each part's place in both and the difference, in points (2 pixels), then colours."""
import argparse
import os

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REF = f"{HERE}/../../design/reference-pack/web/27/27-Golden-Gate-Music.png"
AT = (112, 76)
SIZE = (2246, 1426)


def red(p):
    return p[0] > 200 and p[1] < 140 and p[2] < 150


def below(limit):
    return lambda p: max(p) < limit


ROW = 64      # one entry of the sidebar; ours has "New" in addition, so what follows stands one lower
# name: box in the reference (from the window's corner), which pixels, how much lower ours is
PARTS = {
    "close button": ((20, 30, 72, 76), lambda p: p[0] > 200 and p[1] < 170, 0),
    "Search: icon": ((40, 106, 100, 166), red, 0), "Search: word": ((104, 106, 390, 166), below(150), 0),
    "Home: icon": ((40, 170, 100, 230), red, 0), "Home: word": ((104, 170, 390, 230), below(150), 0),
    "Radio: icon": ((40, 234, 100, 294), red, ROW), "Radio: word": ((104, 234, 390, 294), below(150), ROW),
    "Library": ((20, 322, 200, 358), below(190), ROW),
    "Recently Added: icon": ((40, 362, 100, 422), red, ROW), "Recently Added: word": ((104, 362, 390, 422), below(150), ROW),
    "Artists: icon": ((40, 426, 100, 486), red, ROW), "Artists: word": ((104, 426, 390, 486), below(150), ROW),
    "Albums: icon": ((40, 494, 100, 548), red, ROW), "Albums: word": ((104, 494, 370, 548), below(150), ROW),
    "Songs: icon": ((40, 554, 100, 614), red, ROW), "Songs: word": ((104, 554, 390, 614), below(150), ROW),
    "selected row": ((4, 470, 396, 570), lambda p: 205 < p[0] < 224, ROW),
    "title": ((410, 30, 700, 76), below(170), 0),
    "search field: magnifier": ((1804, 34, 1846, 72), below(200), 0),
    "capsule: shuffle": ((650, 1312, 690, 1356), below(232), 0), "capsule: previous": ((692, 1300, 756, 1370), below(232), 0),
    "capsule: play": ((760, 1290, 824, 1370), below(232), 0), "capsule: next": ((826, 1300, 884, 1370), below(232), 0),
    "capsule: repeat": ((886, 1300, 936, 1370), below(232), 0), "capsule: middle": ((1290, 1296, 1360, 1364), below(232), 0),
    "capsule: lyrics": ((1722, 1306, 1772, 1362), below(232), 0), "capsule: up next": ((1796, 1306, 1846, 1362), below(232), 0),
    "capsule: volume": ((1936, 1300, 2000, 1370), below(232), 0),
}
COLOURS = {"sidebar": (390, 1000), "selected row": (300, 520), "page": (1400, 800), "capsule, middle": (1000, 1334), "capsule, upper edge": (1000, 1300),
           "line below the bar": (800, 104), "line at the capsule's left end": (622, 1334), "line at its lower edge": (1000, 1388), "shade below it": (1000, 1392),
           "search field, middle": (2100, 56)}
MOVED = {"selected row"}
RIGHT = {"capsule: lyrics": 74, "capsule: up next": 74}     # no AirPlay button between them and the volume


def box(im, at, area, wanted, down, right=0):
    x0, y0, x1, y1 = (area[0] + at[0] + right, area[1] + at[1] + down, area[2] + at[0] + right, area[3] + at[1] + down)
    crop = im.crop((x0, y0, x1, y1))
    mask = Image.new("L", crop.size)
    mask.putdata([255 if wanted(p) else 0 for p in crop.get_flattened_data()])
    b = mask.getbbox()
    return b and [(b[0] + area[0]) / 2, (b[1] + area[1]) / 2, (b[2] + area[0]) / 2, (b[3] + area[1]) / 2]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("capture")
    ap.add_argument("--window", default="200,80")
    ap.add_argument("--side-by-side")
    args = ap.parse_args()
    at = tuple(map(int, args.window.split(",")))
    ref, ours = Image.open(REF).convert("RGB"), Image.open(args.capture).convert("RGB")
    worst = 0
    print(f"{'':28}{'Apple: x, y, w, h':>28}{'here':>28}   difference (x, y, w, h) in pt")
    for name, (area, wanted, down) in PARTS.items():
        a, b = box(ref, AT, area, wanted, 0), box(ours, at, area, wanted, down, RIGHT.get(name, 0))
        if not a or not b:
            print(f"{name:28}{a} {b}  NOT FOUND")
            continue
        a, b = ([v[0], v[1], v[2] - v[0], v[3] - v[1]] for v in (a, b))
        d = [q - p for p, q in zip(a, b)]
        worst = max(worst, *map(abs, d))
        print(f"{name:28}{' '.join(f'{v:6.1f}' for v in a):>28}{' '.join(f'{v:6.1f}' for v in b):>28}   {' '.join(f'{v:+5.1f}' for v in d)}")
    for name, (x, y) in COLOURS.items():
        a, b = ref.getpixel((AT[0] + x, AT[1] + y)), ours.getpixel((at[0] + x, at[1] + y + (ROW if name in MOVED else 0)))
        print(f"{name:32}{'#%02x%02x%02x' % a:>10}{'#%02x%02x%02x' % b:>10}   {max(abs(p - q) for p, q in zip(a, b))} of 255")
    print(f"largest difference in place or size: {worst:.1f} pt")
    if args.side_by_side:
        out = Image.new("RGB", (SIZE[0] * 2 + 40, SIZE[1]), "#808080")
        out.paste(ref.crop((*AT, AT[0] + SIZE[0], AT[1] + SIZE[1])), (0, 0))
        out.paste(ours.crop((*at, at[0] + SIZE[0], at[1] + SIZE[1])), (SIZE[0] + 40, 0))
        out.save(args.side_by_side)


if __name__ == "__main__":
    main()
