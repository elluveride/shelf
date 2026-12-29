#!/usr/bin/env python3
"""IDEA2.0 12.2 for text and geometry, pass or fail per surface, at 2x against Apple's stills (fidelity.py does colour and glass):
  text       every letter of the same words within 0.5 px of Apple's, across and up and down, and the same number of lines
  geometry   edges, padding, radii and places of icons within 1 px

    fidelity-layout.py report OUT [NAME]     judge the pictures that `fidelity.py run BUILD OUT` took; exit 1 = something fails that
                                             fidelity-layout.json doesn't explain
    fidelity-layout.py pairs OUT             Apple | Shelf at 4x per piece of text, OUT/text-*.png, to look at

The words are looked for on Shelf's picture by their shape, so nothing but Apple's side has places in fidelity-layout.json."""
import argparse
import json
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fidelity  # noqa: E402

SPEC = json.load(open(os.path.join(HERE, "fidelity-layout.json")))
TEXT, EDGE = .5, 1
LUM = np.array([.2126, .7152, .0722])


def grey(path, corner=(0, 0)):
    return (np.asarray(Image.open(path).convert("RGB")).astype(float) @ LUM)[corner[1]:, corner[0]:]


def ink(im):
    """0..1: how much of each pixel the letters cover. The ground is taken from the rows above and below them."""
    h = len(im)
    top, bottom = np.median(im[:3], 0), np.median(im[-3:], 0)
    k = (np.arange(h) / (h - 1))[:, None]
    d = im - (top * (1 - k) + bottom * k)
    if abs(d.min()) > d.max():
        d = -d
    return np.clip(d / max(np.quantile(d, .995), 1), 0, 1)


def find(words, im):
    """where the words are on a picture: (likeness -1..1, x, y) by normalised cross-correlation"""
    t = words - words.mean()
    shape = [a + b for a, b in zip(im.shape, t.shape)]
    f = np.fft.rfft2(im, shape)
    dot = np.fft.irfft2(f * np.fft.rfft2(t[::-1, ::-1], shape), shape)
    one = np.fft.rfft2(np.ones_like(t), shape)
    total, square = np.fft.irfft2(f * one, shape), np.fft.irfft2(np.fft.rfft2(im ** 2, shape) * one, shape)
    var = np.maximum(square - total ** 2 / t.size, 0)
    like = np.abs(dot) / np.sqrt(np.maximum(var, t.size * 4.) * (t ** 2).sum())
    a, b = t.shape
    like = like[a - 1:im.shape[0], b - 1:im.shape[1]]
    y, x = np.unravel_index(np.argmax(like), like.shape)
    return float(like[y, x]), int(x), int(y)


def moved(a, b, reach=3):
    """how far b lies from a, in px to a tenth: (x, y). b has `reach` + 1 more pixels on every side."""
    n = reach + 1

    def at(dx, dy):
        x, y = int(np.floor(dx)), int(np.floor(dy))
        fx, fy = dx - x, dy - y
        cut = lambda i, j: b[n + j:n + j + a.shape[0], n + i:n + i + a.shape[1]]
        s = (cut(x, y) * (1 - fx) + cut(x + 1, y) * fx) * (1 - fy) + (cut(x, y + 1) * (1 - fx) + cut(x + 1, y + 1) * fx) * fy
        k = (s * a).sum() / max((s * s).sum(), 1e-9)      # heavier or lighter strokes are no movement
        return ((a - k * s) ** 2).sum()
    best = min(((at(x, y), x, y) for x in range(-reach, reach + 1) for y in range(-reach, reach + 1)))[1:]
    for step in (.5, .2, .1):
        best = min(((at(x, y), x, y) for x in np.clip(best[0] + np.arange(-2, 3) * step, -reach, reach - .01)
                    for y in np.clip(best[1] + np.arange(-2, 3) * step, -reach, reach - .01)))[1:]
    return best


def letters(words):
    """columns [from, to) of the pieces with a gap between them"""
    on = np.r_[False, words.max(0) > .25, False]
    a, b = np.where(on[1:] & ~on[:-1])[0], np.where(~on[1:] & on[:-1])[0]
    return [(int(i), int(j)) for i, j in zip(a, b) if j - i > 1]


def place(theirs, ours, box, where):
    """the words in `box` (pt) of Apple's picture: (likeness, x and y on Shelf's in px, [(dx, dy) per letter against that place])"""
    x, y, w, h = (round(v * 2) for v in box)
    words = ink(theirs[y:y + h, x:x + w])
    cols = np.where(words.max(0) > .25)[0]
    a, b = max(cols[0] - 2, 0), min(cols[-1] + 3, w)
    words, x = words[:, a:b], x + a
    wx, wy, ww, wh = (round(v * 2) for v in where)
    like, fx, fy = find(words, ours[wy:wy + wh, wx:wx + ww])
    fx, fy = fx + wx, fy + wy
    m = 4
    shelf = np.pad(ink(ours[fy:fy + h, fx - m:fx + words.shape[1] + m]), ((m, m), (0, 0)))
    out = []
    for i, j in letters(words):
        i, j = max(i - 1, 0), min(j + 1, words.shape[1])
        out.append(moved(words[:, i:j], shelf[:, i:j + 2 * m]))
    return like, fx - x, fy - y, out, (x, y, words.shape[1], h), (fx, fy)


def measure(im, how, box):
    """one place on a picture in px. how: "x" or "y" = the strongest edge across or down in the box; "x+" "y+" = where,
    coming from the left or top, the plain ground ends (glass, whose rim has several edges), "x-" "y-" = the same from the right or bottom; "l" "r" "t" "b" "cx" "cy" = the
    left, right, top or bottom end or the middle of what is drawn there on plain ground"""
    x, y, w, h = (round(v * 2) for v in box)
    cut = im[y:y + h, x:x + w]
    if how[-1] in "+-":
        p = np.median(cut, 0 if how[0] == "x" else 1)
        p = p if how[1] == "+" else p[::-1]
        away = np.abs(p - np.median(p[:4]))
        k = int(np.argmax(away > max(away.max() * .35, 5)))
        if k == 0:
            return float("nan")            # nothing but ground: the box is in the wrong place
        return (x if how[0] == "x" else y) + float(k if how[1] == "+" else len(p) - k)
    if how in "xy":
        p = np.median(cut, 0 if how == "x" else 1)
        step = np.abs(np.diff(p))
        k = int(step.argmax())
        near = slice(max(k - 1, 0), k + 2)
        return (x if how == "x" else y) + float((step[near] * np.arange(len(step))[near]).sum() / max(step[near].sum(), 1e-9)) + 1
    ground = np.median(np.r_[cut[0], cut[-1], cut[:, 0], cut[:, -1]])
    d = np.abs(cut - ground)
    d = np.clip(d / max(np.quantile(d, .98), 1), 0, 1)

    def ends(p):   # to a part of a pixel: how far the outermost one is covered
        on = np.where(p > .5)[0]
        a, b = on[0], on[-1]
        return a - (p[a - 1] if a else 0), b + 1 + (p[b + 1] if b + 1 < len(p) else 0)
    l, r = ends(d.max(0))
    t, b = ends(d.max(1))
    return float({"l": x + l, "r": x + r, "t": y + t, "b": y + b, "cx": x + (l + r) / 2, "cy": y + (t + b) / 2}[how])


def places(s, im, mine):
    """{name: px}, each against the place it is counted from"""
    raw = {n: measure(im, g[0], g[2] if mine and len(g) > 2 and g[2] else g[1]) for n, g in s.get("geometry", {}).items()}
    return {n: raw[n] - (raw[g[3]] if len(g) > 3 else 0) for n, g in s.get("geometry", {}).items()}


def surfaces(out, only=""):
    for name, s in SPEC["surfaces"].items():
        if only in name:
            p = f"{out}/{s['picture']}.png"
            yield name, s, grey(fidelity.still(s["still"]), s.get("corner", (0, 0))), grey(p) if os.path.exists(p) else None


def report(a):
    known, bad, ok = SPEC["open"], [], 0

    def verdict(what, good, text):
        nonlocal ok
        why = known.get(what)
        print(f"{'pass ' if good else 'FAIL '} {what:<44} {text}{'   ' + why if why and not good else ''}")
        ok += good
        if not good and not why:
            bad.append(what)

    for name, s, theirs, ours in surfaces(a.out, a.name):
        if ours is None:
            verdict(name, False, "no picture of Shelf's")
            continue
        a_, b_ = places(s, theirs, False), places(s, ours, True)
        for n in a_:
            if n.endswith("(ref)"):       # only something to count from
                continue
            d = b_[n] - a_[n]
            verdict(f"{name}, {n}", round(abs(d), 1) <= EDGE, f"{a_[n] / 2:7.1f} pt, Shelf {b_[n] / 2:7.1f}: {d:+.1f} px")
        rows = {}
        for words, box in s.get("text", {}).items():
            like, dx, dy, each, *_ = place(theirs, ours, box, s["where"])
            if like < .7:
                verdict(f"{name}: {words}", False, f"not found (likeness {like:.2f})")
                continue
            off = [v * 2 for v in s.get("offset", (0, 0))]
            xs, ys = np.array([e[0] for e in each]) + dx - off[0], np.array([e[1] for e in each]) + dy - off[1]
            if "grid" in s:               # icons: other things in Shelf's folder, so in any cell of the same grid
                gx, gy = (v * 2 for v in s["grid"])
                xs, ys = xs - round(np.median(xs) / gx) * gx, ys - round(np.median(ys) / gy) * gy
            if s.get("anywhere"):         # another grid altogether: the letters among themselves
                xs = xs - np.median(xs)
            rows[words] = float(np.median(ys))
            up = ys - np.median(ys) if words not in s.get("level", s.get("text", {})) else ys
            verdict(f"{name}: {words}", bool(max(np.abs(xs).max(), np.abs(up).max()).round(1) <= TEXT),
                    f"across {xs[0]:+.1f} .. {xs[-1]:+.1f}, worst {xs[np.abs(xs).argmax()]:+.1f}; down {np.median(ys):+.1f} px")
        for one, two in s.get("pitch", []):    # rows that stand elsewhere because Shelf's list holds other things
            if one in rows and two in rows:
                verdict(f"{name}: {one} to {two}", round(abs(rows[two] - rows[one]), 1) <= TEXT, f"{rows[two] - rows[one]:+.1f} px")
    print(f"RESULT {'ok' if not bad else 'FAILED: ' + ', '.join(bad)} ({ok} pass)")
    return bool(bad)


def pairs(a):
    for name, s, theirs, ours in surfaces(a.out, a.name):
        if ours is None:
            continue
        strips = []
        for words, box in s.get("text", {}).items():
            like, *_, (x, y, w, h), (fx, fy) = place(theirs, ours, box, s["where"])
            t, o = theirs[y:y + h, x:x + w], ours[fy:fy + h, fx:fx + w]
            strips.append(np.concatenate([t, o, np.abs(ink(t) - ink(o)) * 255]))
        if not strips:
            continue
        im = Image.new("L", (max(i.shape[1] for i in strips) * 4, sum(len(i) * 4 + 8 for i in strips)), 128)
        y = 0
        for i in strips:
            im.paste(Image.fromarray(i.clip(0, 255).astype(np.uint8)).resize((i.shape[1] * 4, len(i) * 4), Image.NEAREST), (0, y))
            y += len(i) * 4 + 8
        im.save(f"{a.out}/text-{name.replace(' ', '-')}.png")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("report", "pairs"))
    ap.add_argument("out")
    ap.add_argument("name", nargs="?", default="")
    a = ap.parse_args()
    return {"report": report, "pairs": pairs}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
