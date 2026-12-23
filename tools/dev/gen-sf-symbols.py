#!/usr/bin/env python3
"""Export the SF Symbols Shelf uses from Apple's SF Pro font to apple-assets/symbols/<name>.svg.

SF Pro carries every SF Symbol as a glyph in the private use area (U+100000 up). The symbol name -> character table
is apple-assets/symbols/names.json (aliases.json: names Apple has since changed). Only names the code can ask for are exported: every string literal in the
sources that is a symbol name, every Shelf stand-in, and everything icon-map.json and doc-types.json use.

    tools/dev/gen-sf-symbols.py            export what is missing or changed
    tools/dev/gen-sf-symbols.py --list     only print the names
    tools/dev/gen-sf-symbols.py NAME ...   also export these

Needs python-fonttools and SF-Pro.ttf (shelf-assets fetch-fonts). The output is Apple artwork: private repo only.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
OUT = REPO / "apple-assets/symbols"
STANDINS = REPO / "shelfkit/symbols"
ICON_DATA = REPO / "shelfkit/icons"
FONT = Path.home() / ".local/share/fonts/shelf/SF-Pro.ttf"
WEIGHT = 500    # at 13 pt on a 1x display Regular strokes fall below one pixel; Medium matches the 2x references
OPSZ = 17
BOX_EM = 1.25   # SFSymbol.qml gives a symbol of point size p a box of 1.25 p

# Shelf's own names -> the SF Symbol that shows the same thing (Apple's renames are in aliases.json)
ALIASES = {"cursorarrow": "pointer.arrow", "note.text": "text.page"}
LITERAL = re.compile(r"""["']([a-z0-9]+(?:\.[a-z0-9]+)*)["']""")


def table() -> dict[str, str]:
    """Symbol name -> character, Apple's older names included."""
    chars = json.loads((OUT / "names.json").read_text(encoding="utf-8"))
    for old, new in {**json.loads((OUT / "aliases.json").read_text(encoding="utf-8")), **ALIASES}.items():
        if old not in chars and new in chars:
            chars[old] = chars[new]
    return chars


def source_files() -> list[Path]:
    out = []
    for top in ("apps", "shell", "portal", "shelfkit", "kwin", "session", "agent"):
        for ext in ("*.qml", "*.js", "*.cpp", "*.h", "*.py"):
            out += [p for p in (REPO / top).rglob(ext) if "tests" not in p.parts and "build" not in p.parts]
    return out


def data_names() -> set[str]:
    """Symbols named by the icon recipes and document types."""
    names: set[str] = set()

    def walk(x):
        if isinstance(x, dict):
            for k, v in x.items():
                if k in ("symbol", "badge") and isinstance(v, str):
                    names.add(v)
                walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)
    for f in ICON_DATA.glob("*.json"):
        data = json.loads(f.read_text(encoding="utf-8"))
        walk(data)
        names |= set(data.get("folders", {}).values())
    return names


def used_names(known: set[str]) -> set[str]:
    names = {p.stem for p in STANDINS.glob("*.svg")} | data_names()
    for f in source_files():
        for n in LITERAL.findall(f.read_text(encoding="utf-8", errors="ignore")):
            # one-word literals ("star", "house") are ordinary words too: those count only as stand-ins or recipes
            if "." in n and n in known:
                names.add(n)
    return names


def multicolour(name: str) -> bool:
    f = STANDINS / f"{name}.svg"
    return f.exists() and "accent" in f.read_text(encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="*")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--font", type=Path, default=FONT)
    a = ap.parse_args()
    chars = table()
    known = set(chars)
    names = sorted(used_names(known) | set(a.names))
    if a.list:
        print("\n".join(names))
        return 0

    from fontTools.pens.boundsPen import BoundsPen
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.pens.transformPen import TransformPen
    from fontTools.ttLib import TTFont

    font = TTFont(a.font)
    em, cap = font["head"].unitsPerEm, font["OS/2"].sCapHeight
    cmap = font.getBestCmap()
    glyphs = font.getGlyphSet(location={"wght": WEIGHT, "opsz": OPSZ, "wdth": 100})
    kept, unknown, written = 0, [], 0
    for name in names:
        glyph = cmap.get(ord(chars[name])) if name in known else None
        if glyph is None:
            unknown.append(name)
            continue
        if multicolour(name):     # weather: recoloured per layer, which a font glyph can't be
            continue
        bounds = BoundsPen(glyphs)
        glyphs[glyph].draw(bounds)
        if not bounds.bounds:
            unknown.append(name)
            continue
        x0, y0, x1, y1 = bounds.bounds
        width = glyphs[glyph].width
        # the box is centred like Apple's text layout does it: on the advance width and the cap height's middle;
        # a symbol bigger than the box gets a bigger one, so nothing is cut off
        cx, cy = width / 2, cap / 2
        half = max(BOX_EM * em / 2, *(abs(v) for v in (x0 - cx, x1 - cx, y0 - cy, y1 - cy)))
        k = 100 / (2 * half)
        pen = SVGPathPen(glyphs, ntos=lambda v: f"{v:.2f}".rstrip("0").rstrip("."))
        glyphs[glyph].draw(TransformPen(pen, (k, 0, 0, -k, (half - cx) * k, (half + cy) * k)))
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" color="#000000">'
               f'<path fill="currentColor" d="{pen.getCommands()}"/></svg>\n')
        dest = OUT / f"{name}.svg"
        kept += 1
        if not dest.exists() or dest.read_text(encoding="utf-8") != svg:
            dest.write_text(svg, encoding="utf-8")
            written += 1
    print(f"{kept} symbols, {written} written; Shelf's own drawing stays for: {', '.join(unknown) or 'none'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
