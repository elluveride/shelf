#!/usr/bin/env python3
"""Makes the tiny font with which session/music/userContent.css notices a whole-page theme, and writes it into that file.

A style sheet can't read a theme, but it can lay the theme's text out and see how wide it gets. In this font every character has
no width at all, except the two words that only themes for the whole page are full of: "guide-" (the sidebar's parts) and
"browse-" (the pages). Each of them is a "ligature" 2000 px wide at 1 px. "guide-width" doesn't count: lyrics themes need that one.
    tools/dev/music-theme-font.py            writes it
    tools/dev/music-theme-font.py --count FILE...    how often the words are in these themes
Needs python-fonttools."""
import base64
import io
import re
import sys
from pathlib import Path

CSS = Path(__file__).resolve().parents[2] / "session/music/userContent.css"
WORDS, IGNORED = ["guide-", "browse-"], ["guide-width"]
UPEM, WIDE = 16, 32000   # 2000 em: far more than any run of characters this font hasn't got


def count(text):
    return len(re.findall("|".join(WORDS), text)) - len(re.findall("|".join(IGNORED), text))


def font():
    from fontTools.feaLib.builder import addOpenTypeFeaturesFromString
    from fontTools.fontBuilder import FontBuilder
    from fontTools.ttLib.tables._g_l_y_f import Glyph
    letters = sorted(set("".join(WORDS + IGNORED)))
    name = {c: "hyphen" if c == "-" else c for c in letters}
    order = [".notdef", "none", "hit", *name.values()]
    fb = FontBuilder(UPEM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap({c: name.get(chr(c), "none") for c in range(0x20, 0x250)})
    fb.setupGlyf({g: Glyph() for g in order})
    fb.setupHorizontalMetrics({g: (WIDE if g == "hit" else 0, 0) for g in order})
    fb.setupHorizontalHeader(ascent=UPEM, descent=0)
    fb.setupNameTable({"familyName": "shelf-theme-words", "styleName": "Regular"})
    fb.setupOS2()
    fb.setupPost(keepGlyphNames=False)
    rules = [(w, "none") for w in IGNORED] + [(w, "hit") for w in WORDS]   # the longest match wins
    addOpenTypeFeaturesFromString(fb.font, "languagesystem DFLT dflt; feature rlig {\n" + "".join(
        f"sub {' '.join(name[c] for c in w)} by {g};\n" for w, g in rules) + "} rlig;")
    fb.font["head"].created = fb.font["head"].modified = 0
    fb.font.recalcTimestamp = False
    out = io.BytesIO()
    fb.font.save(out)
    return out.getvalue()


if __name__ == "__main__":
    if sys.argv[1:2] == ["--count"]:
        for f in sys.argv[2:]:
            print(count(Path(f).read_text(encoding="utf-8")), f)
        sys.exit()
    css = CSS.read_text(encoding="utf-8")
    new, n = re.subn(r"(font-family: shelf-theme-words; src: url\(data:font/ttf;base64,)[^)]*", lambda m: m[1] + base64.b64encode(font()).decode(), css)
    if n != 1:
        sys.exit("userContent.css has no place for the font")
    CSS.write_text(new, encoding="utf-8")
    print("written")
