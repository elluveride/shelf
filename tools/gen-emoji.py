#!/usr/bin/env python3
"""The Emoji & Symbols viewer's data: Unicode's emoji-test.txt and CLDR's English names and keywords -> data/emoji/emoji.tsv,
which is kept in the repository (data/emoji/README.md) and read by shell/backend/emojistore.cpp.

  gen-emoji.py --emoji-test FILE --annotations en.xml --derived en.xml [--out data/emoji/emoji.tsv]

emoji-test.txt is in Arch's unicode-emoji; the annotations are common/annotations/en.xml and common/annotationsDerived/en.xml of
the CLDR release (Arch's unicode-cldr leaves the first out). Same input, same bytes out.

A line is `@Section`, `#comment` or: text, name, further keywords (|), Emoji version, skin tones (space), separated by tabs.
"""
import argparse
import re
import unicodedata
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SECTIONS = [("Smileys & People", ("Smileys & Emotion", "People & Body")), ("Animals & Nature", ("Animals & Nature",)),
            ("Food & Drink", ("Food & Drink",)), ("Activity", ("Activities",)), ("Travel & Places", ("Travel & Places",)),
            ("Objects", ("Objects",)), ("Symbols", ("Symbols",)), ("Flags", ("Flags",))]
# plain characters that a keyboard doesn't have, drawn in the text font
CHARACTERS = [("Arrows", [(0x2190, 0x21FF)]), ("Currency", [(0x24, 0x24), (0xA2, 0xA5), (0x20A0, 0x20C0)]),
              ("Math", [(0xB1, 0xB1), (0xD7, 0xD7), (0xF7, 0xF7), (0xBC, 0xBE), (0x2150, 0x215E), (0x2070, 0x208E), (0x2200, 0x22FF)]),
              ("Punctuation", [(0xA1, 0xA1), (0xA7, 0xA7), (0xAB, 0xAB), (0xB6, 0xB7), (0xBB, 0xBB), (0xBF, 0xBF), (0x2010, 0x2027), (0x2030, 0x205E)]),
              ("Bullets & Stars", [(0x25A0, 0x25FF), (0x2605, 0x2606), (0x2660, 0x2667), (0x2713, 0x2718), (0x2729, 0x274B)]),
              ("Technical", [(0x2300, 0x23CF)]), ("Letterlike", [(0xA9, 0xA9), (0xAE, 0xAE), (0xB0, 0xB0), (0x2100, 0x214F)])]
KEYS = {"\u2318": "command key", "\u2325": "option key|alt key", "\u21e7": "shift key", "\u2303": "control key", "\u238b": "escape key",
        "\u232b": "delete key|backspace", "\u2326": "forward delete key", "\u21ea": "caps lock", "\u21e5": "tab key", "\u23ce": "return key|enter"}
TONE = re.compile(r"(?:medium-|)(?:light|dark) skin tone|medium skin tone")


def base_name(name):
    """'kiss: woman, man, light skin tone, dark skin tone' -> 'kiss: woman, man'"""
    head, colon, rest = name.partition(": ")
    kept = [p for p in rest.split(", ") if p and not TONE.fullmatch(p)]
    return head + (": " + ", ".join(kept) if colon and kept else "")


def tones(text):
    t = [c for c in text if 0x1F3FB <= ord(c) <= 0x1F3FF]
    return t[0], t[-1]


def main():
    a = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    a.add_argument("--emoji-test", type=Path, required=True)
    a.add_argument("--annotations", type=Path, required=True)
    a.add_argument("--derived", type=Path, required=True)
    a.add_argument("--out", type=Path, default=ROOT / "data/emoji/emoji.tsv")
    a = a.parse_args()

    names, words = {}, {}
    for f in (a.derived, a.annotations):
        for e in ET.parse(f).iter("annotation"):
            if e.get("type") == "tts":
                names[e.get("cp")] = e.text
            else:
                words[e.get("cp")] = [w.strip() for w in e.text.split("|")]

    test = a.emoji_test.read_text(encoding="utf-8")
    groups, group, base = {}, None, {}
    for line in test.splitlines():
        if line.startswith("# group: "):
            group = line[9:]
        m = re.match(r"([0-9A-F ]+?) *; fully-qualified +# \S+ E(\d+\.\d+) (.+)", line)
        if not m or group == "Component":
            continue
        text, name = "".join(chr(int(c, 16)) for c in m[1].split()), m[3]
        if any(0x1F3FB <= ord(c) <= 0x1F3FF for c in text):
            of = base_name(name)
            base[of if of in base else of.partition(": ")[0]]["tones"].append(text)   # "kiss: person, person" is a "kiss"
        else:
            base[name] = {"text": text, "name": name, "version": m[2], "tones": []}
            groups.setdefault(group, []).append(base[name])

    def keywords(text, name):
        have = set(re.findall(r"\w+", name.lower()))
        bare = text.replace("\ufe0f", "")
        return [w for w in words.get(text, words.get(bare, [])) if not set(re.findall(r"\w+", w.lower())) or not set(re.findall(r"\w+", w.lower())) <= have]

    version = re.search(r"^# Version: (\S+)", test, re.M)[1]
    out = [f"# Made by tools/gen-emoji.py from Unicode Emoji {version} and CLDR's English annotations. (c) Unicode, Inc., LICENSE.txt"]
    seen = set()
    for title, parts in SECTIONS:
        out.append("@" + title)
        for e in (e for p in parts for e in groups[p]):
            seen.add(e["text"].replace("\ufe0f", ""))
            e["tones"].sort(key=tones)   # two people: the first one's tone is the row, the second one's the column
            out.append("\t".join((e["text"], e["name"], "|".join(keywords(e["text"], e["name"])), e["version"], " ".join(e["tones"]))))
    for title, ranges in CHARACTERS:
        out.append("@" + title)
        for c in (chr(n) for lo, hi in ranges for n in range(lo, hi + 1)):
            if c in seen or unicodedata.category(c)[0] in "CZ":
                continue
            name = unicodedata.name(c).lower()
            out.append("\t".join((c, name, "|".join(([names[c]] if names.get(c, name) != name else []) + ([KEYS[c]] if c in KEYS else []) + keywords(c, name)), "", "")))
    a.out.write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"{a.out}: {len(base)} emoji, {sum(len(e['tones']) for e in base.values())} skin tones, {len(out)} lines")


if __name__ == "__main__":
    main()
