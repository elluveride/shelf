#!/usr/bin/env python3
"""Shelf's own wallpapers and sounds, for computers without the owner's Apple asset pack (IDEA2.0.md 4.1, 10.1).

Everything here is drawn and computed by this script, from no picture or recording, so the output is ours.

    placeholders.py --own DIR     while Shelf is built without Apple's files: the whole set, for /usr/share/shelf/own
        wallpapers/<name>-{light,dark}.jpg, sounds/<id>.wav
    placeholders.py               at a first login without a pack: the default wallpaper and the sounds, in
        $SHELF_PLACEHOLDERS or ~/.local/share/shelf/placeholders. Where the packages brought the set, only links to it.
Needs python-pillow + python-numpy.
"""
from __future__ import annotations

import argparse
import math
import os
import sys
import wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(os.environ.get("SHELF_PLACEHOLDERS", Path.home() / ".local/share/shelf/placeholders"))
OWN = Path(os.environ.get("SHELF_OWN_ART", Path(__file__).resolve().parents[2] / "share/shelf/own"))   # beside /usr/lib/shelf

# ------------------------------------------------------------------ wallpapers: layers of land and water, from the sky down
# name: (sky top, sky bottom, one colour per layer from far to near), (the same for Dark Mode), shape seed
WALLPAPERS = {
    "tide": (("#e9f1f5", "#c5dfe9", "#a3cddd", "#7cb5cd", "#559abb", "#3a7ca3", "#2b608a", "#234a71"),
             ("#1c2a3a", "#23384b", "#20394f", "#1c3449", "#182d41", "#142638", "#101f2f", "#0c1826"), 3),
    "dusk": (("#f7e9dc", "#f3cdb6", "#e8b09c", "#d38f8c", "#b2738a", "#8a5d86", "#64507c", "#46426a"),
             ("#2a2233", "#4a3042", "#472e43", "#3d2a40", "#33253b", "#292034", "#201a2b", "#181422"), 8),
    "moss": (("#eff2e4", "#d9e4c8", "#bdd2ab", "#9abb8d", "#76a076", "#558463", "#3f6a54", "#305346"),
             ("#1d2723", "#293a32", "#25372f", "#20312a", "#1b2a24", "#16231e", "#121c18", "#0e1613"), 14),
    "clay": (("#f4f1ec", "#e6dfd6", "#d8cdc1", "#c5b6a8", "#ad9b8e", "#918176", "#74685f", "#5a524c"),
             ("#252321", "#35312e", "#322e2b", "#2b2826", "#252220", "#1f1d1b", "#191716", "#131211"), 21),
}


def _rgb(c: str):
    return np.array([int(c[i:i + 2], 16) for i in (1, 3, 5)], np.float32)


def wallpaper(w: int, h: int, dark: bool, name: str = "tide") -> Image.Image:
    light, night, seed = WALLPAPERS[name]
    colours = [_rgb(c) for c in (night if dark else light)]
    layers = colours[2:]
    rng = np.random.default_rng(seed)
    u = np.linspace(0, 1, w, dtype=np.float32)
    edges = []
    for i in range(len(layers)):   # nearer layers are lower, with longer and higher waves
        t = i / (len(layers) - 1)
        base, amp = 0.36 + 0.47 * t, 0.030 + 0.045 * t
        e = np.full(w, base, np.float32)
        for k, part in ((1, 1.0), (2, 0.45), (3, 0.16)):
            e += amp * part * np.sin(2 * math.pi * (k * (1.05 - 0.45 * t) * u + rng.random()), dtype=np.float32)
        edges.append(e)
    out = np.empty((h, w, 3), np.uint8)
    noise = np.random.default_rng(27)
    for top in range(0, h, 128):   # in stripes: this runs at a first login, perhaps in 3 GB
        v = ((np.arange(top, min(h, top + 128), dtype=np.float32) + 0.5) / h)[:, None]
        t = np.clip(v / 0.55, 0, 1)[..., None]
        img = np.broadcast_to(colours[0] * (1 - t) + colours[1] * t, (len(v), w, 3)).copy()
        for i, (edge, colour) in enumerate(zip(edges, layers)):
            d = v - edge[None, :]                                      # above 0: inside the layer
            shade = np.exp(-np.clip(-d, 0, None) / 0.035) * (0.22 if dark else 0.10)   # each throws a soft shadow on those behind
            img *= (1 - shade)[..., None]
            depth = np.clip(d / 0.34, 0, 1)[..., None]
            after = layers[min(i + 1, len(layers) - 1)]
            body = colour * (1 - 0.30 * depth) + after * 0.30 * depth
            rim = np.exp(-np.clip(d, 0, None) / 0.010)[..., None] * (0.05 if dark else 0.16)
            body = body + (255 - body) * rim
            img += (body - img) * np.clip(d * 1333 + 0.5, 0, 1)[..., None]
        img += noise.standard_normal(img.shape, np.float32) * 0.8      # against banding
        out[top:top + len(v)] = np.clip(img + 0.5, 0, 255).astype(np.uint8)
    return Image.fromarray(out, "RGB")


# ------------------------------------------------------------------ sounds: a few struck tones, computed
RATE = 48000


def _t(seconds: float):
    return np.arange(int(RATE * seconds)) / RATE


def _struck(freq, seconds, decay, partials=((1, 1.0),), attack=0.004):
    t = _t(seconds)
    s = sum(a * np.sin(2 * np.pi * freq * k * t) * np.exp(-t * decay * (0.6 + 0.4 * k)) for k, a in partials)
    return s * np.clip(t / attack, 0, 1)


def _mix(*parts):   # (start in seconds, samples)
    out = np.zeros(max(int(RATE * at) + len(s) for at, s in parts))
    for at, s in parts:
        i = int(RATE * at)
        out[i:i + len(s)] += s
    return out


def _noise(seconds, low, high, seed):
    n = int(RATE * seconds)
    f = np.fft.rfft(np.random.default_rng(seed).standard_normal(n))
    hz = np.fft.rfftfreq(n, 1 / RATE)
    f *= np.exp(-(low / np.maximum(hz, 1)) ** 2) * np.exp(-(hz / high) ** 2)
    s = np.fft.irfft(f, n)
    return s / np.abs(s).max()


def _fade(seconds, seed, low, high, decay):
    return _noise(seconds, low, high, seed) * np.exp(-_t(seconds) * decay)


def _drop():
    t = _t(0.35)
    return np.sin(2 * np.pi * (520 * t + 1560 * t ** 2)) * np.exp(-t * 16) * np.clip(t / 0.003, 0, 1)


def _pulse():
    t = _t(0.44)
    return np.sin(2 * np.pi * 370 * t) * (0.5 - 0.5 * np.cos(2 * np.pi * t / 0.22))


def _rustle():
    return _mix(*[(0.05 * i + 0.012 * (i % 3), _noise(0.09, 700 - 60 * i, 5200 - 500 * i, 10 + i) * np.hanning(int(RATE * 0.09)) * (1 - 0.13 * i))
                  for i in range(6)])


GLASS = ((1, 1.0), (2.76, 0.28), (5.4, 0.08))
WOOD = ((1, 1.0), (3.9, 0.22), (9.2, 0.05))
STRING = ((1, 1.0), (2, 0.5), (3, 0.3), (4, 0.18), (5, 0.1))
SOUNDS = {   # id -> (samples, loudest point)
    # what Shelf itself plays
    "notification": lambda: (_mix((0, _struck(659.3, 0.9, 6, GLASS)), (0.11, _struck(987.8, 1.0, 6, GLASS))), 0.42),
    "alert": lambda: (_mix((0, _struck(523.3, 0.5, 11, WOOD)), (0.09, _struck(392.0, 0.6, 10, WOOD))), 0.5),
    "screenshot": lambda: (_mix((0, _fade(0.05, 1, 900, 7000, 90)), (0.07, _fade(0.08, 2, 500, 5000, 60) * 0.7)), 0.4),
    "volume-tick": lambda: (_struck(1318.5, 0.07, 70, WOOD, 0.001), 0.3),
    "trash": lambda: (_rustle(), 0.35),
    "login": lambda: (_mix(*[(0.13 * i, _struck(f, 2.2 - 0.13 * i, 2.2, GLASS, 0.02)) for i, f in enumerate((261.6, 392.0, 523.3, 659.3))]), 0.4),
    # to choose from in Settings > Sound (ShellSettings::alertSounds)
    "chime": lambda: (_mix((0, _struck(784.0, 1.2, 4.5, GLASS)), (0.16, _struck(1174.7, 1.3, 4.5, GLASS))), 0.42),
    "drop": lambda: (_drop(), 0.5),
    "knock": lambda: (_mix((0, _struck(196, 0.18, 34, WOOD, 0.001)), (0.13, _struck(220, 0.22, 32, WOOD, 0.001))), 0.6),
    "marimba": lambda: (_mix(*[(0.09 * i, _struck(f, 0.7, 9, WOOD)) for i, f in enumerate((523.3, 659.3, 784.0))]), 0.45),
    "pluck": lambda: (_struck(440, 0.8, 7, STRING, 0.002), 0.45),
    "pulse": lambda: (_pulse(), 0.4),
    "ripple": lambda: (_mix(*[(0.07 * i, _struck(f, 0.6, 9, GLASS)) for i, f in enumerate((1174.7, 987.8, 880.0, 659.3))]), 0.38),
    "wood": lambda: (_struck(330, 0.35, 22, WOOD, 0.001), 0.6),
}


# ------------------------------------------------------------------ files
def _save(p: Path, write) -> Path:   # whole or not at all: a full disk must not leave half a wallpaper that nobody draws again
    part = p.with_name(p.name + ".part")
    try:
        write(part)
        os.replace(part, p)
    finally:
        part.unlink(missing_ok=True)
    return p


def _wallpaper(p: Path, w: int, h: int, dark: bool, name: str) -> Path:
    im = wallpaper(w, h, dark, name)
    if p.suffix == ".jpg":
        return _save(p, lambda f: im.save(f, "JPEG", quality=93, subsampling=0))
    return _save(p, lambda f: im.save(f, "PNG", compress_level=1))   # the default takes three times as long to save a tenth


def _sound(p: Path, sid: str) -> Path:
    s, peak = SOUNDS[sid]()
    s = s / np.abs(s).max() * peak
    end = min(len(s), int(RATE * 0.01))
    s[-end:] *= np.linspace(1, 0, end)

    def write(f):
        with open(f, "wb") as raw, wave.open(raw, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes((s * 32767).astype("<i2").tobytes())
    return _save(p, write)


def _link(p: Path, to: Path) -> Path:
    p.unlink(missing_ok=True)
    p.symlink_to(to)
    return p


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", type=Path, default=OUT)
    ap.add_argument("--own", type=Path, help="draw the whole set there")
    ap.add_argument("--size")
    ap.add_argument("--only", choices=["wallpapers", "sounds"])
    a = ap.parse_args(argv)
    out = a.own or a.out
    w, h = map(int, (a.size or ("3840x2400" if a.own else "2560x1600")).split("x"))
    first, wallpapers = [], []
    walls = out / "wallpapers"
    shipped = [OWN / f"wallpapers/tide-{m}.jpg" for m in ("light", "dark")]
    if a.only in (None, "sounds") and (a.own or not (OWN / "sounds").is_dir()):
        (out / "sounds").mkdir(parents=True, exist_ok=True)
        first += [(_sound, out / "sounds" / f"{sid}.wav", sid) for sid in SOUNDS]
    if a.only in (None, "wallpapers"):
        walls.mkdir(parents=True, exist_ok=True)
        if a.own:
            wallpapers += [(_wallpaper, walls / f"{n}-{'dark' if d else 'light'}.jpg", w, h, d, n) for n in WALLPAPERS for d in (False, True)]
        else:
            for d in (False, True):
                p = walls / f"golden-gate-placeholder-{'dark' if d else 'light'}.png"
                wallpapers.append((_link, p, shipped[d]) if shipped[d].exists() else (_wallpaper, p, w, h, d, "tide"))
    # Somebody may be waiting for his first login, perhaps on a small computer: few at a time.
    # The wallpapers come last: shelf-firstrun draws everything again until they are there, so a login that was cut short is made up for.
    failed = 0
    with ProcessPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
        for jobs in (first, wallpapers):
            for done in [pool.submit(*job) for job in jobs]:
                try:
                    print(done.result())
                except OSError as e:
                    failed = 1
                    print(e, file=sys.stderr)
    return failed


if __name__ == "__main__":
    raise SystemExit(main())
