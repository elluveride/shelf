#!/usr/bin/env python3
"""Nothing of the glass may show outside its rounded corners. Compares shots of a surface with the empty desktop:
  tools/dev/kwin-shot.sh build OUT light-desktop light-cc light-menu:apple light-spotlight:lock
  python3 tools/dev/glass-corners.py OUT"""
import sys

import numpy as np
from PIL import Image

# scenario: corners as (name, x, y, dx, dy): the corner pixel of the bounding box and the direction into the shape
# (1440x900 harness). Surfaces with a drop shadow are checked for a step instead (SHADOWED).
CORNERS = {
    "light-cc": [("sound BL", 1133, 486, 1, -1), ("now playing TR", 1425, 43, -1, 1), ("display TL", 1133, 347, 1, 1)],
    "light-menu_apple": [("menu BR", 201, 335, -1, -1), ("menu BL", 12, 334, 1, -1)],
    "light-spotlight_lock": [("field TL", 460, 343, 1, 1), ("field BR", 979, 427, -1, -1), ("results TR", 979, 439, -1, 1)],
}
SHADOWED = {"light-spotlight_lock"}   # metrics.centerPanel's drop shadow


def main():
    out = sys.argv[1]
    base = np.asarray(Image.open(f"{out}/light-desktop.png").convert("RGB")).astype(int)
    bad = 0
    for name, corners in CORNERS.items():
        shot = np.asarray(Image.open(f"{out}/{name}.png").convert("RGB")).astype(int)
        diff = np.abs(shot - base).max(2)
        for label, x, y, dx, dy in corners:
            leak = [int(diff[y + dy * j, x + dx * i]) for i in range(3) for j in range(3 - i)]   # the outermost triangle
            if name in SHADOWED:   # from 14 px outside to 8 px inside the corner pixel (outside the r36+ arc): only the
                # shadow may show there, which grows by a level or two per step; a square leak is a jump
                leak = [int(diff[y + dy * i, x + dx * i]) for i in range(-14, 9, 2)]
                ok = max(abs(p - q) for p, q in zip(leak, leak[1:])) <= 2 and max(leak) <= 16
            else:
                ok = max(leak) == 0
            bad += not ok
            print("ok  " if ok else "FAIL", name, label, leak)
    print("RESULT", "FAILED" if bad else "ok")
    sys.exit(bool(bad))


main()
