#!/usr/bin/env python3
"""Side-by-side reference vs Shelf captures for the owner's M2 eye test (IDEA.md 10).

    compare.py SHOTDIR OUTDIR [--refs design/reference-pack/web] [--spec tools/dev/compare.json]

SHOTDIR holds kwin-shot.sh captures named <scenario>@<W>x<H>.png (see run-compare.sh). Each pair is cropped in
points from both images (the reference scaled by 1/refScale), stacked reference-above-Shelf with labels, and written
to OUTDIR/<n>-<name>.png plus OUTDIR/index.html. Output stays out of git (it contains Apple screenshots).
"""
from __future__ import annotations

import argparse
import html
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

REPO = Path(__file__).resolve().parents[2]


def resolve(rect, w, h):
    x, y, rw, rh = rect
    if x < 0:
        x = w + x
    if y < 0:
        y = h + y
    return (round(x), round(y), round(x + rw), round(y + rh))


def label(img: Image.Image, text: str) -> Image.Image:
    bar = 22
    out = Image.new("RGB", (img.width, img.height + bar), (24, 24, 26))
    out.paste(img, (0, bar))
    ImageDraw.Draw(out).text((8, 5), text, fill=(235, 235, 240))
    return out


def pair_image(pair: dict, refs: Path, shots: Path) -> Image.Image:
    ref = Image.open(refs / pair["ref"]).convert("RGB")
    s = pair["refScale"]
    ref_pt = ref.resize((round(ref.width / s), round(ref.height / s)), Image.LANCZOS)
    shot = Image.open(shots / f"{pair['shot']}.png").convert("RGB")
    a = ref_pt.crop(resolve(pair.get("refRect", pair["rect"]), ref_pt.width, ref_pt.height))
    b = shot.crop(resolve(pair["rect"], shot.width, shot.height))
    z = pair.get("zoom", 1)
    if z != 1:
        a = a.resize((a.width * z, a.height * z), Image.LANCZOS)
        b = b.resize((b.width * z, b.height * z), Image.LANCZOS)
    a = label(a, f"Golden Gate reference ({pair['ref']}, scaled 1/{s})")
    b = label(b, f"Shelf ({pair['shot']})")
    w = max(a.width, b.width)
    out = Image.new("RGB", (w, a.height + b.height + 6), (60, 60, 64))
    out.paste(a, (0, 0))
    out.paste(b, (0, a.height + 6))
    return out


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("shots", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--refs", type=Path, default=REPO / "design/reference-pack/web")
    ap.add_argument("--spec", type=Path, default=REPO / "tools/dev/compare.json")
    a = ap.parse_args(argv)
    spec = json.loads(a.spec.read_text(encoding="utf-8"))
    a.out.mkdir(parents=True, exist_ok=True)
    rows = []
    for i, pair in enumerate(spec["pairs"], 1):
        try:
            img = pair_image(pair, a.refs, a.shots)
        except FileNotFoundError as e:
            print(f"skip {pair['name']}: {e.filename} missing", file=sys.stderr)
            continue
        name = f"{i:02d}-{pair['name'].replace(' ', '-').replace('(', '').replace(')', '')}.png"
        img.save(a.out / name)
        rows.append(f"<h2>{html.escape(pair['name'])}</h2><img src='{name}'>")
        print(a.out / name)
    (a.out / "index.html").write_text(
        "<!doctype html><meta charset=utf-8><title>Shelf M2 eye test</title>"
        "<style>body{background:#1c1c1e;color:#eee;font:14px system-ui;margin:24px}img{max-width:100%}</style>"
        "<h1>Shelf vs Golden Gate</h1>" + "".join(rows), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
