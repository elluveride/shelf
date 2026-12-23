#!/usr/bin/env python3
"""Scale the icon pack (apple-assets/icons/{collected,pack}) to the sizes Shelf asks for: OUT/<px>/<id>.png.

Run by the build (CMake target shelf-icons); the package installs OUT as /usr/share/shelf/icons, where every Shelf
process finds it (shelfkit/src/icons.h), so new icons reach a PC with the package and nothing has to be imported.
Only icons that changed are scaled again. `pack` wins over `collected`.

    tools/build-icons.py SOURCE_DIR OUT_DIR
"""
from __future__ import annotations

import os
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

SIZES = (16, 32, 64, 128, 256, 512, 1024)


def sources(root: Path) -> dict[str, Path]:
    found: dict[str, Path] = {}
    for sub in ("collected", "pack"):
        for p in sorted((root / sub).glob("*.png")):
            found[p.stem.lower()] = p
    return found


def scale(job: tuple[Path, Path]) -> None:
    from PIL import Image, ImageFilter
    src, out = job
    im = Image.open(src).convert("RGBA")
    # premultiplied, so transparent pixels' colour doesn't bleed into the edges
    pre = im.convert("RGBa")
    for px in SIZES:
        dest = out / str(px) / src.name
        if px > 256 and im.width < px:      # never enlarged: the shell takes the biggest there is
            dest.unlink(missing_ok=True)
            continue
        if im.width == px:
            small = im
        else:
            small = pre.resize((px, px), Image.Resampling.LANCZOS).convert("RGBA")
            if px <= 32:      # a little sharpening keeps small glyphs readable, as Apple's own small sizes do
                alpha = small.getchannel("A")
                small = small.filter(ImageFilter.UnsharpMask(radius=0.6, percent=60, threshold=0))
                small.putalpha(alpha)
        tmp = dest.with_suffix(".tmp")
        small.save(tmp, "PNG", optimize=px <= 256)
        os.replace(tmp, dest)


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    found = sources(root)
    for px in SIZES:
        (out / str(px)).mkdir(parents=True, exist_ok=True)
        for old in (out / str(px)).glob("*"):
            if not any(old.name == p.name for p in found.values()):
                old.unlink()
    me = Path(__file__).stat().st_mtime
    todo = []
    for p in found.values():
        made = [out / str(px) / p.name for px in SIZES if px <= 256]
        if not all(m.exists() and m.stat().st_mtime >= max(p.stat().st_mtime, me) for m in made):
            todo.append((p, out))
    with ProcessPoolExecutor(max(1, (os.cpu_count() or 2) - 1)) as pool:
        list(pool.map(scale, todo))
    print(f"icons: {len(found)} in the pack, {len(todo)} scaled")
    return 0


if __name__ == "__main__":
    sys.exit(main())
