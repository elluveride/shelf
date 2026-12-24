#!/usr/bin/env python3
"""Measure one animation in a screen recording (or in a folder of captures), frame by frame.

    rec-motion.py strip VIDEO START FRAMES X,Y,W,H OUT.png [--cols 8] [--every 1] [--zoom 1]
    rec-motion.py fit   VIDEO START FRAMES X,Y,W,H --rect X,Y,W,H [--origin X,Y] [--close] [--shift] [--free 80] [--smin .3] [--smax 1.3]
    rec-motion.py edges VIDEO START FRAMES X,Y,W,H --rect X,Y,W,H [--close]     outline of an opaque window, per frame
    rec-motion.py track VIDEO START FRAMES X,Y,W,H --rect X,Y,W,H [--reach 40] [--reachy 4] [--close]   where a piece of it is
    rec-motion.py progress VIDEO START FRAMES X,Y,W,H

X,Y,W,H is the area that is looked at, in pixels of the recording. The first extracted frame must be the still picture
before the animation, the last one the still picture after it.

fit: a panel or window (--rect: where it stands at rest) that zooms and fades. Every frame is explained as
"background + the resting panel, scaled by s about the origin and drawn with opacity a"; s and a are solved per frame
(least squares, sub-pixel), so nothing is read off faint edges. --close: the panel is there first. --shift: solve for a
sideways and vertical move in place of the scale. The error column is what the model doesn't explain, as a share of
the panel's own contrast: large values mean the model is wrong (content that changes, blur, other things that move).
progress: projection on the way from the first to the last frame (exact for a plain fade)."""
import argparse
import json
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw


def fps_of(path):
    s = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v", "-show_entries", "stream=r_frame_rate", "-of", "json", path]))
    a, b = map(int, s["streams"][0]["r_frame_rate"].split("/"))
    return a / b


def frames(path, start, n, box):
    x, y, w, h = box
    pre = max(0, start - 3)
    raw = subprocess.check_output(["ffmpeg", "-v", "error", "-threads", "4", "-ss", f"{pre}", "-i", path, "-ss", f"{start - pre:.4f}", "-frames:v", str(n),
                                   "-vf", f"crop={w}:{h}:{x}:{y}", "-pix_fmt", "rgb24", "-f", "rawvideo", "-"])
    return np.frombuffer(raw, np.uint8).reshape(-1, h, w, 3)


def warp(img, s, o, d=(0, 0)):
    """img scaled by s about o and moved by d, float32 HxWxC; outside = 0"""
    h, w = img.shape[:2]
    m = (1 / s, 0, o[0] - (o[0] + d[0]) / s, 0, 1 / s, o[1] - (o[1] + d[1]) / s)
    return np.dstack([np.asarray(Image.fromarray(img[..., c]).transform((w, h), Image.AFFINE, m, Image.BILINEAR)) for c in range(img.shape[2])])


def fit(fr, rect, origin, box, close=False, shift=False, smin=.3, smax=1.3, step=2, free=0):
    fr = fr[:, ::step, ::step].astype(np.float32)
    rx, ry = (rect[0] - box[0]) / step, (rect[1] - box[1]) / step
    rw, rh = rect[2] / step, rect[3] / step
    o = ((origin[0] - box[0]) / step, (origin[1] - box[1]) / step) if origin else (rx + rw / 2, ry + rh / 2)
    still = (fr[0] if close else fr[-1])
    back = (fr[-1] if close else fr[0])
    mask = np.zeros(back.shape[:2] + (1,), np.float32)
    inset = 2
    mask[round(ry) + inset:round(ry + rh) - inset, round(rx) + inset:round(rx + rw) - inset] = 1
    layer = np.dstack([still * mask, mask])
    norm = float(np.sqrt((((still - back) * mask) ** 2).sum()))
    # pixels the panel can reach at any size looked at
    out = []

    def err(f, p):
        l = warp(layer, p[0], o, (p[1], p[2]))
        m = l[..., 3:]
        d = l[..., :3] - back * m                 # what opacity 1 would add
        g = (f - back) * (m > .5)
        d = d * (m > .5)
        den = float((d * d).sum())
        a = float((g * d).sum()) / den if den > 1 else 0
        a = min(1.0, max(0, a))
        # everything that isn't background and isn't explained counts, inside the panel's largest reach
        # (not outside both rectangles: there is only the shadow, which would pull the size up)
        r = (f - back) - a * d
        return float(np.sqrt((r * r)[(m[..., 0] > .5) | rest].sum())) / norm, a

    rest = mask[..., 0] > 0
    reach = rest if not shift else np.ones(back.shape[:2], bool)
    last = (1.0, 0.0, 0.0)
    order = range(len(fr)) if close else range(len(fr) - 1, -1, -1)
    for i in order:
        f = fr[i]
        base = float(np.sqrt((((f - back) ** 2)[reach]).sum())) / norm
        if base < .02:
            out.append((i, None, None, None, 0, base))
            continue
        if shift:
            cands = [(1.0, x, y) for x in np.arange(-rw, rw, 8) for y in ((0,) if rw >= 0 else ())] + [(1.0, 0, y) for y in np.arange(-rh, rh, 8)]
        else:
            cands = [(s, 0, 0) for s in np.arange(smin, smax, .02)]
        if free:   # zoom and a vertical move together
            cands = [(s, 0, y) for s in np.arange(smin, smax, .04) for y in np.arange(-free / step, free / step + 1, 6)]
        cands += [last]
        best = min((err(f, c) + (c,) for c in cands), key=lambda t: t[0])
        st = 4.0 if shift else .01
        while free and st > .0006:
            c = best[2]
            near = [(c[0] + a, 0, c[2] + b * 150) for a in (-st, 0, st) for b in (-st, 0, st)]
            b = min((err(f, n) + (n,) for n in near), key=lambda t: t[0])
            if b[0] < best[0]:
                best = b
            else:
                st /= 2
        while st > (.05 if shift else .0006):
            c = best[2]
            near = [(c[0], c[1] + dx, c[2] + dy) for dx in (-st, 0, st) for dy in (-st, 0, st)] if shift else [(c[0] + dx, 0, 0) for dx in (-st, st)]
            b = min((err(f, n) + (n,) for n in near), key=lambda t: t[0])
            if b[0] < best[0]:
                best = b
            else:
                st /= 2
        last = best[2]
        out.append((i, best[2][0], best[2][1] * step, best[2][2] * step, best[1], best[0]))
    return sorted(out)


def progress(fr):
    f = fr[:, ::2, ::2].astype(np.float32)
    d = f[-1] - f[0]
    n = float((d * d).sum()) or 1
    return [float(((x - f[0]) * d).sum()) / n for x in f]


def edges(fr, rect, box, close=False):
    """left, right, top, bottom of an opaque window per frame, from where the difference to the background reaches half
    of what it is just inside: independent of the fade, and below one pixel. Rows and columns through its middle."""
    back = (fr[-1] if close else fr[0]).astype(np.float32)
    x, y, w, h = rect[0] - box[0], rect[1] - box[1], rect[2], rect[3]
    out = []

    def cross(prof, at, sign):
        """prof runs across the edge near index `at`; inside is on the `sign` side"""
        r = np.arange(int(max(0, at - 60)), int(min(len(prof), at + 60)))
        v = prof[r]
        inside = np.median(v[-12:] if sign > 0 else v[:12])
        outside = np.median(v[:12] if sign > 0 else v[-12:])
        if inside - outside < 3:
            return None
        half = (inside + outside) / 2
        idx = np.where((v[:-1] < half) != (v[1:] < half))[0]
        if not len(idx):
            return None
        k = max(idx, key=lambda i: abs(v[i + 1] - v[i]))
        return float(r[k] + (half - v[k]) / (v[k + 1] - v[k]))
    for f in fr:
        d = np.abs(f - back).max(2)
        col = d[int(y + .3 * h):int(y + .7 * h)].mean(0)
        row = d[:, int(x + .3 * w):int(x + .7 * w)].mean(1)
        e = [cross(col, x, 1), cross(col, x + w, -1), cross(row, y, 1), cross(row, y + h, -1)]
        out.append(e)
    return out


def track(fr, rect, box, close=False, reach=40, reachy=None):
    """where the piece of the resting panel inside rect is in every frame: best normalised correlation of
    (frame - background) with (resting picture - background), so the fade doesn't matter. Two pieces far apart tell a
    zoom from a slide. (dx, dy, correlation, opacity) per frame."""
    f = fr.astype(np.float32).mean(3)
    still, back = (f[0], f[-1]) if close else (f[-1], f[0])
    x, y, w, h = (int(round(v)) for v in (rect[0] - box[0], rect[1] - box[1], rect[2], rect[3]))
    t = (still - back)[y:y + h, x:x + w]
    t0 = t - t.mean()
    nt = float((t0 * t0).sum())
    H, W = still.shape
    ry = reach if reachy is None else reachy
    ys = range(max(0, y - ry), min(H - h, y + ry) + 1)
    xs = range(max(0, x - reach), min(W - w, x + reach) + 1)
    out = []
    for g in f:
        area = (g - back)[ys[0]:ys[-1] + h, xs[0]:xs[-1] + w]
        # correlation by FFT, windowed variance by integral images
        sh = (area.shape[0] + h, area.shape[1] + w)
        c = np.fft.irfft2(np.fft.rfft2(area, sh) * np.conj(np.fft.rfft2(t0, sh)), sh)[:len(ys), :len(xs)]
        ii = np.pad(area.cumsum(0).cumsum(1), ((1, 0), (1, 0)))
        i2 = np.pad((area.astype(np.float64) ** 2).cumsum(0).cumsum(1), ((1, 0), (1, 0)))
        win = lambda q: q[h:, w:] - q[:-h, w:] - q[h:, :-w] + q[:-h, :-w]  # noqa: E731
        var = np.maximum(win(i2) - win(ii) ** 2 / (w * h), 0)
        ncc = c / np.sqrt(np.maximum(var, w * h * .5) * nt)
        k = np.unravel_index(int(np.argmax(ncc)), ncc.shape)
        best = float(ncc[k])

        def sub(a, b, d):   # parabola through three samples
            q = a - 2 * b + d
            return 0.0 if abs(q) < 1e-9 else float(np.clip((a - d) / (2 * q), -.5, .5))
        dy = sub(ncc[k[0] - 1, k[1]], best, ncc[k[0] + 1, k[1]]) if 0 < k[0] < ncc.shape[0] - 1 else 0
        dx = sub(ncc[k[0], k[1] - 1], best, ncc[k[0], k[1] + 1]) if 0 < k[1] < ncc.shape[1] - 1 else 0
        out.append((xs[k[1]] + dx - x, ys[k[0]] + dy - y, best, float(c[k]) / nt))
    return out


def strip(fr, out, cols, every, zoom, fps):
    pick = list(range(0, len(fr), every))
    h, w = round(fr.shape[1] * zoom), round(fr.shape[2] * zoom)
    im = Image.new("RGB", (cols * (w + 4), -(-len(pick) // cols) * (h + 16)), "white")
    d = ImageDraw.Draw(im)
    for k, i in enumerate(pick):
        x, y = (k % cols) * (w + 4), (k // cols) * (h + 16)
        im.paste(Image.fromarray(fr[i]).resize((w, h), Image.LANCZOS), (x, y + 14))
        d.text((x + 2, y + 1), f"{i}  {i * 1000 / fps:.0f} ms", fill="black")
    im.save(out)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=["strip", "fit", "edges", "track", "progress"])
    p.add_argument("video")
    p.add_argument("start", type=float)
    p.add_argument("frames", type=int)
    p.add_argument("box")
    p.add_argument("out", nargs="?")
    p.add_argument("--rect")
    p.add_argument("--origin")
    p.add_argument("--close", action="store_true")
    p.add_argument("--shift", action="store_true")
    p.add_argument("--smin", type=float, default=.3)
    p.add_argument("--smax", type=float, default=1.3)
    p.add_argument("--free", type=float, default=0, help="fit: also solve a vertical move of up to this many px")
    p.add_argument("--reach", type=int, default=40)
    p.add_argument("--reachy", type=int)
    p.add_argument("--cols", type=int, default=8)
    p.add_argument("--every", type=int, default=1)
    p.add_argument("--zoom", type=float, default=1)
    a = p.parse_args()
    four = lambda s: tuple(float(v) for v in s.split(","))  # noqa: E731
    box = tuple(int(v) for v in four(a.box))
    fps = fps_of(a.video)
    fr = frames(a.video, a.start, a.frames, box)
    if a.what == "strip":
        strip(fr, a.out, a.cols, a.every, a.zoom, fps)
    elif a.what == "edges":
        for i, e in enumerate(edges(fr, four(a.rect), box, a.close)):
            size = lambda p, q: "      -" if p is None or q is None else f"{q - p:7.1f}"  # noqa: E731
            print(f"{i:3d} {i * 1000 / fps:6.0f} ms  " + " ".join("      -" if v is None else f"{v:7.1f}" for v in e) + f"   width {size(e[0], e[1])}  height {size(e[2], e[3])}")
    elif a.what == "track":
        for i, (dx, dy, c, al) in enumerate(track(fr, four(a.rect), box, a.close, a.reach, a.reachy)):
            print(f"{i:3d} {i * 1000 / fps:6.0f} ms  " + (f"dx {dx:+7.2f}  dy {dy:+7.2f}  opacity {al:.3f}  (correlation {c:.3f})" if c > .5 else f"not found ({c:.2f})"))
    elif a.what == "progress":
        print(" ".join(f"{i}:{v:.3f}" for i, v in enumerate(progress(fr))))
    else:
        if not a.rect:
            sys.exit("fit needs --rect")
        for i, s, dx, dy, al, e in fit(fr, four(a.rect), four(a.origin) if a.origin else None, box, a.close, a.shift, a.smin, a.smax, 2, a.free):
            print(f"{i:3d} {i * 1000 / fps:6.0f} ms  " + ("not there" if s is None else (f"x {dx:+7.1f} y {dy:+7.1f}" if a.shift else f"scale {s:.4f}" + (f"  y {dy:+6.1f}" if a.free else "")) + f"  opacity {al:.3f}") + f"  error {e:.3f}")


if __name__ == "__main__":
    main()
