#!/usr/bin/env python3
"""Generate 'Shelf Terminal Blocks': Unicode Block Elements (U+2580-U+259F) and the sextants of Symbols for Legacy
Computing (U+1FB00-U+1FB3B, 2x3 sub-cells; the fastfetch Apple logo uses them) drawn edge-to-edge in a terminal cell.

macOS Terminal draws block characters itself so they tile without seams. qtermwidget only does that for box
drawing (U+2500-257F) and falls back to a system font for blocks, whose glyphs don't fill the line height
(striped fastfetch logos, gappy btop bars). shelf-terminal registers this font as SF Mono's first fallback; its
cell box matches SF Mono's metrics (numbers below, from the font's hhea/hmtx tables), so every block fills its
cell exactly.  Usage: gen-blockfont.py OUT.ttf
"""
import sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

UPM, ASC, DESC, ADV = 2048, 1950, 494, 1266   # SF Mono: unitsPerEm, hhea ascent/-descent, advance
H = ASC + DESC


def rects_for(cp):
    """Filled rects for a block element as fractions of the cell: (x0, y0, x1, y1), y from the top."""
    e = 1 / 8
    if cp == 0x2580: return [(0, 0, 1, 0.5)]                                    # upper half
    if 0x2581 <= cp <= 0x2588: return [(0, 1 - (cp - 0x2580) * e, 1, 1)]        # lower 1/8 .. full
    if 0x2589 <= cp <= 0x258F: return [(0, 0, 1 - (cp - 0x2588) * e, 1)]        # left 7/8 .. 1/8
    if cp == 0x2590: return [(0.5, 0, 1, 1)]                                    # right half
    if cp == 0x2594: return [(0, 0, 1, e)]                                      # upper 1/8
    if cp == 0x2595: return [(1 - e, 0, 1, 1)]                                  # right 1/8
    if 0x2591 <= cp <= 0x2593:                                                  # light/medium/dark shade
        return None
    quads = {0x2596: "3", 0x2597: "4", 0x2598: "1", 0x2599: "134", 0x259A: "14", 0x259B: "123",
             0x259C: "124", 0x259D: "2", 0x259E: "23", 0x259F: "234"}
    q = {"1": (0, 0, .5, .5), "2": (.5, 0, 1, .5), "3": (0, .5, .5, 1), "4": (.5, .5, 1, 1)}
    return [q[c] for c in quads[cp]]


def shade(level):
    """Dot pattern on a 4x8 sub-grid: 1 = 25 %, 2 = 50 %, 3 = 75 % coverage."""
    out = []
    for r in range(8):
        for c in range(4):
            on = {1: (r % 2 == 0 and (c + r // 2) % 2 == 0), 2: (r + c) % 2 == 0,
                  3: not (r % 2 == 0 and (c + r // 2) % 2 == 0)}[level]
            if on:
                out.append((c / 4, r / 8, (c + 1) / 4, (r + 1) / 8))
    return out


# Edges on the cell boundary overshoot it. qtermwidget rounds the cell up to whole pixels (SF Mono 11px: glyph box
# 13.1px, cell 14px; advance 6.8px, cell 7px) and clips each glyph to its cell, which left a ~1px gap under every
# row and seams between cells. Overshooting down and to both sides fills the rounding slack; the clip trims the rest.
OVER_TOP, OVER_BOTTOM, OVER_SIDE = 0.0, 0.12, 0.08


def sextant_rects(cp):
    """U+1FB00.. enumerate the 2x3 patterns 1..62 minus 21 (left column, = U+258C) and 42 (right column, = U+2590).
    Bit i (0..5) = cell (row i//2, column i%2)."""
    v = cp - 0x1FB00 + 1
    if v >= 21: v += 1
    if v >= 42: v += 1
    return [((i % 2) / 2, (i // 2) / 3, (i % 2 + 1) / 2, (i // 2 + 1) / 3) for i in range(6) if v >> i & 1]


def glyph(rects):
    pen = TTGlyphPen(None)
    for x0, y0, x1, y1 in rects:
        X0 = round(x0 * ADV - (OVER_SIDE * ADV if x0 == 0 else 0))
        X1 = round(x1 * ADV + (OVER_SIDE * ADV if x1 == 1 else 0))
        Y0 = round(ASC - y1 * H - (OVER_BOTTOM * H if y1 == 1 else 0))   # font y grows upwards from the baseline
        Y1 = round(ASC - y0 * H + (OVER_TOP * H if y0 == 0 else 0))
        pen.moveTo((X0, Y0)); pen.lineTo((X0, Y1)); pen.lineTo((X1, Y1)); pen.lineTo((X1, Y0)); pen.closePath()
    return pen.glyph()


def main(out):
    order, cmap, glyphs, metrics = [".notdef", "space"], {0x20: "space"}, {}, {}
    glyphs[".notdef"] = TTGlyphPen(None).glyph(); glyphs["space"] = TTGlyphPen(None).glyph()
    for cp in range(0x2580, 0x25A0):
        name = f"uni{cp:04X}"
        r = rects_for(cp)
        glyphs[name] = glyph(r if r is not None else shade(cp - 0x2590))
        order.append(name); cmap[cp] = name
    for cp in range(0x1FB00, 0x1FB3C):
        name = f"u{cp:05X}"
        glyphs[name] = glyph(sextant_rects(cp))
        order.append(name); cmap[cp] = name
    for n in order:
        metrics[n] = (ADV, 0)
    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics(metrics)
    fb.setupHorizontalHeader(ascent=ASC, descent=-DESC)
    fb.setupNameTable({"familyName": "Shelf Terminal Blocks", "styleName": "Regular"})
    fb.setupOS2(sTypoAscender=ASC, sTypoDescender=-DESC, sTypoLineGap=0, usWinAscent=ASC, usWinDescent=DESC,
                xAvgCharWidth=ADV)
    fb.font["OS/2"].panose.bProportion = 9   # monospaced
    fb.setupPost(isFixedPitch=1)
    fb.save(out)


if __name__ == "__main__":
    main(sys.argv[1])
