#!/usr/bin/env python3
"""Motion of the centre panels (Spotlight, its results, Jarvis, Apps), frame by frame, next to macOS 27's measured
tables (design/reference-pack/web/27/SPEC-center-panel-motion.md).

    center-motion.py run BUILD OUT [--slow 8] [--picture FILE] [--dark] [--size 1408x881] [--only open,results,...]
    center-motion.py report OUT                 print the tables again from OUT/motion.json

`run` starts tools/dev/kwin-shot.sh (nested KWin, throwaway home, mock Jarvis) with SHELF_MOTION_SLOW, so every
animation runs `slow` times slower and a capture falls on every 60 fps frame however busy the machine is; all times
printed are animation time. With --slow 1 it runs at full speed and also reports how far the glass (blurred backdrop)
and the drawn panel are apart in the same capture.
The backdrop is a 1 px checkerboard: glass blurs it away, so the panel's outline is where the pattern ends, shadow or
not. With --picture the frames are kept for strips and only the timing of the frames is printed.
"""
import argparse
import json
import os
import subprocess
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
F = 1000 / 60   # ms per frame of the recordings
APPLE = {   # per 60 fps frame, 1 = first frame on which the panel can be seen
    "open": {"frames": [1, 2, 3, 4, 5, 6, 7, 8],
             "width": [1.083, 1.062, 1.044, 1.031, 1.016, 1.008, 1.003, 1.0],
             "strength": [.49, .76, .99, .99, .99, 1, 1, 1]},
    "results": {"frames": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 19, 22],
                "width": [.42, .52, .64, .69, .76, .84, .90, .94, .965, .99, 1, 1.008, 1.005, 1],
                "height": [.37, .50, .59, .67, .74, .83, .88, .92, .96, .985, 1, 1.012, 1.003, 1],
                "strength": [.05, .13, .21, .32, .45, .58, .70, .79, .87, .93, .96, .99, 1, 1]},
    "close": {"frames": [1, 2, 3, 4, 5], "strength": [.67, .32, .17, .06, 0]},
    # recording B: the screen changes at 30 fps, so every other frame; width as a fraction of the 520 pt pill
    "think": {"frames": [2, 4, 6, 8, 11, 15, 19], "width": [.844, .552, .404, .325, .270, .277, .285]},
    # recording C (MacMost, 30 fps), pt / final size; two frames of the recording are repeats and left out
    "answer": {"frames": [2, 6, 8, 12, 16, 18, 22, 24], "width": [.43, .53, .685, .87, .955, 1.0, 1.014, 1.017],
               "height": [.133, .258, .465, .743, .882, .975, 1, 1]},
}
APPLE["apps"] = {"frames": APPLE["open"]["frames"], "width": APPLE["open"]["width"], "strength": APPLE["open"]["strength"]}
APPLE["appsclose"] = APPLE["close"]
LEN = {"open": 260, "results": 480, "close": 150, "think": 420, "answer": 700, "apps": 260, "appsclose": 150, "retype": 420}
KEYS = {c: k for row, b in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44)) for k, c in enumerate(row, b)}
KEYS[" "] = 57


# ------------------------------------------------------------------ inside the nested session
def inside(a):
    import dbus
    bus = dbus.SessionBus()
    shot = dbus.Interface(bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2"), "org.kde.KWin.ScreenShot2")
    shell = dbus.Interface(bus.get_object("org.shelf.Shell", "/Shell", introspect=False), "org.shelf.Shell")
    fi = os.environ["CENTER_FAKEINPUT"]

    def grab():
        r, wr = os.pipe()
        t = time.monotonic()
        meta = shot.CaptureWorkspace({"native-resolution": True}, dbus.types.UnixFd(wr))
        os.close(wr)
        data = bytearray()
        while chunk := os.read(r, 1 << 22):
            data += chunk
        os.close(r)
        h, st = int(meta["height"]), int(meta["stride"])
        img = np.frombuffer(bytes(data), np.uint8).reshape(h, st)[:, :int(meta["width"]) * 4].reshape(h, -1, 4)
        return t, img if int(meta.get("format", 5)) in (16, 17, 18) else img[..., [2, 1, 0, 3]]

    def keys(*codes):
        subprocess.run([fi, *[str(x) for c in codes for x in ("key", c)]], check=True)

    from PIL import Image

    def burst(name, act, ms):
        before = grab()[1]
        t0 = time.monotonic()
        act()
        frames = []
        # animation time, plus what the trigger needs to get through (Baloo, D-Bus, a busy machine)
        while time.monotonic() - t0 < ms * a.slow / 1000 + 0.5:
            t, img = grab()
            frames.append(((t - t0) * 1000, img))
        time.sleep(0.6 * a.slow)
        final = grab()[1]
        d = f"{a.out}/{name}"
        os.makedirs(d, exist_ok=True)
        Image.fromarray(before[..., :3]).save(f"{d}/before.png", compress_level=1)
        Image.fromarray(final[..., :3]).save(f"{d}/final.png", compress_level=1)
        idx = []
        for i, (t, img) in enumerate(frames):
            Image.fromarray(img[..., :3]).save(f"{d}/{i:03d}.png", compress_level=1)
            idx.append(round(t, 1))
        json.dump({"ms": idx, "slow": a.slow}, open(f"{d}/index.json", "w"))
        print(name, len(frames), "frames", flush=True)

    grab()
    want = a.only.split(",")
    if "open" in want:
        burst("open", lambda: shell.ShowSpotlight("", ignore_reply=True), LEN["open"])
    else:
        shell.ShowSpotlight("")
        time.sleep(1.5)
    if "results" in want:
        burst("results", lambda: keys(KEYS["c"]), LEN["results"])
        burst("retype", lambda: keys(KEYS["a"]), LEN["retype"])
    if "close" in want:
        burst("close", lambda: shell.CloseAll(ignore_reply=True), LEN["close"])
    shell.CloseAll()
    time.sleep(1)
    if "think" in want:
        shell.ShowSpotlight("why is pluto no longer a planet")
        time.sleep(0.5 + 0.6 * a.slow)
        burst("think", lambda: keys(15), LEN["think"] + LEN["answer"] + 900)
        shell.CloseAll()
        time.sleep(1)
    if "apps" in want:
        burst("apps", lambda: shell.ToggleApps(ignore_reply=True), LEN["apps"])
        burst("appsclose", lambda: shell.CloseAll(ignore_reply=True), LEN["close"])


# ------------------------------------------------------------------ measuring
def lum(path):
    from PIL import Image
    return np.asarray(Image.open(path).convert("L"), np.float32)


def amp(img):   # contrast of the 1 px checkerboard, 0 where it is blurred away
    d = np.abs(np.diff(img, axis=1))
    k = np.ones(5) / 5
    return np.apply_along_axis(lambda r: np.convolve(r, k, "same"), 1, d)


def runs(ratio, inside_, outside):
    """First and last index of the stretch where the pattern is gone."""
    thr = (inside_ + outside) / 2
    hit = np.where(ratio < thr)[0]
    return (int(hit[0]), int(hit[-1]) + 1) if len(hit) > 60 else None


def outline(img, before, box):
    """(x0, x1, y1, strength) of the glass inside box = (x0, y0, x1, y1), whose top edge is fixed."""
    x0, y0, x1, y1 = box
    a = amp(img[y0:y1, x0:x1]) / np.maximum(amp(before[y0:y1, x0:x1]), 20)   # (other shadows cancel out)
    # text and buttons have contrast of their own, but not everywhere: take the calmest pixels
    band = np.percentile(a[8:20], 20, axis=0)
    c = (x1 - x0) // 2
    deep = float(np.median(band[c - 30:c + 30]))
    outside = 1 - .2 * (1 - deep)   # the shadow takes a fifth of the contrast at the panel's sides
    r = runs(band, deep, outside) if deep < .95 else None
    if not r:
        return None
    col = np.percentile(a[:, r[0] + 8:r[1] - 8], 10, axis=1)
    clear = col >= (deep + outside) / 2   # going down: where the pattern is back and stays (the Dock is glass too)
    end = next((y for y in range(12, len(clear) - 4) if clear[y:y + 4].all()), None)
    return x0 + r[0], x0 + r[1], y0 + end if end else None


def in_step(d, y, cx, half):
    """Glass against content: the width of the blurred area and of the drawn (dark) body in the same capture, along the
    middle of the pill. Returns [(ms, difference of the left edge, of the right edge)] in px against the end state."""
    def edges(img):
        a = amp(img[y - 3:y + 3, cx - half:cx + half]).mean(0) / 120
        deep = float(np.median(a[half - 150:half - 120]))
        if deep > .35:
            return None
        g = np.where(a < (deep + 1 - .2 * (1 - deep)) / 2)[0]
        m = img[y - 3:y + 3, cx - half:cx + half].mean(0)
        m = (m[1:] + m[:-1]) / 2
        inner, outer = float(np.median(m[half - 150:half - 120])), float(min(m[2:8].mean(), m[-8:-2].mean()))
        c = np.where(m < (inner + outer) / 2)[0]
        return (g[0] - c[0], g[-1] - c[-1]) if len(g) and len(c) else None
    end = edges(lum(f"{d}/final.png"))
    rows = [(t, edges(lum(f))) for t, f in frames(d)]
    return [(t, int(e[0] - end[0]), int(e[1] - end[1])) for t, e in rows if e]


def frames(d):
    meta = json.load(open(f"{d}/index.json"))
    return [(t / meta["slow"], f"{d}/{i:03d}.png") for i, t in enumerate(meta["ms"])]


def track(d, box, probe, empty=None):
    before, final = lum(f"{empty or d}/before.png"), lum(f"{d}/final.png")
    px0, py0, px1, py1 = probe
    base = before[py0:py1, px0:px1].mean()
    out = []
    for t, f in frames(d):
        img = lum(f)
        o = outline(img, before, box)
        out.append({"t": round(t, 2), "w": o[1] - o[0] if o else None, "h": o[2] - box[1] if o and o[2] else None,
                    "mean": float(img[py0:py1, px0:px1].mean() - base)})
    f = outline(final, before, box)
    return out, (f[1] - f[0], (f[2] or box[3]) - box[1]) if f else None, float(final[py0:py1, px0:px1].mean() - base)


def compare(name, ours, apple):
    """ours: {key: [(ms, value)]} in animation time. Finds the start offset that fits best (the recordings only say on
    which frame something was first visible) and prints both per frame."""
    from itertools import chain
    keys = [k for k in ("width", "height", "strength") if k in apple and k in ours]

    def at(series, t):
        ts = [x[0] for x in series]
        return float(np.interp(t, ts, [x[1] for x in series]))
    best = min((float(np.mean([abs(at(ours[k], n * F + o) - v) for k in keys for n, v in zip(apple["frames"], apple[k])])), o)
               for o in np.arange(-40, 400, 1.0))
    off = best[1]
    print(f"\n== {name}   (frame 1 of the recording = {F + off:.0f} ms after our trigger)")
    print("frame    " + "".join(f"{n:>7}" for n in apple["frames"]))
    worst = {}
    for k in keys:
        mine = [at(ours[k], n * F + off) for n in apple["frames"]]
        diff = [m - v for m, v in zip(mine, apple[k])]
        # how many ms away our curve has Apple's value: the error in time
        lag = []
        for n, v in zip(apple["frames"], apple[k]):
            ts = np.arange(-40, 40, 1.0)
            hit = [abs(x) for x in ts if abs(at(ours[k], n * F + off + x) - v) < .01]
            lag.append(min(hit) if hit else None)
        print(f"{k:<9}" + "".join(f"{v:7.3f}" for v in apple[k]) + "   macOS")
        print(f"{'':<9}" + "".join(f"{v:7.3f}" for v in mine) + "   Shelf")
        worst[k] = {"max": round(max(map(abs, diff)), 3), "rms": round(float(np.sqrt(np.mean(np.square(diff)))), 3),
                    "ms": max([x for x in lag if x is not None], default=None)}
        print(f"{'':<9}" + "".join(f"{v:+7.3f}" for v in diff) + f"   off by at most {worst[k]['max']}, rms {worst[k]['rms']}; same value within {worst[k]['ms']} ms")
    return worst


def report(out):
    W, H = json.load(open(f"{out}/size.json"))
    cx, top = W // 2, round(H * .38)
    res = {}
    has = lambda n: os.path.exists(f"{out}/{n}/index.json")
    pill = (cx - 330, top, cx + 330, top + 86)

    def norm(tr, fin, key, i):
        return [(x["t"], x[key] / fin[i]) for x in tr if x[key]]

    if has("open"):
        box = (cx - 330, top - 4, cx + 330, top + 100)
        tr, fin, m = track(f"{out}/open", (box[0], top + 25, box[2], top + 60), (cx + 60, top + 20, cx + 160, top + 60))
        res["open"] = compare("Search or Ask opens", {"width": norm(tr, fin, "w", 0), "strength": [(x["t"], x["mean"] / m) for x in tr]}, APPLE["open"])
        steps = in_step(f"{out}/open", top + 43, cx, 330)
        late = [x for x in steps if max(abs(x[1]), abs(x[2])) > 1]
        print(f"glass and content: {len(steps)} captures while it opens, {len(late)} with the edges more than 1 px apart"
              + (f", worst {max(max(abs(x[1]), abs(x[2])) for x in steps)} px at {[x[0] for x in late][:4]}" if late else ""))
    if has("results"):
        ptop = top + 86 + 11
        box = (cx - 300, ptop, cx + 300, min(H - 90, ptop + 430))
        tr, fin, m = track(f"{out}/results", box, (cx - 40, ptop + 24, cx + 40, ptop + 60))
        res["results"] = compare("results panel grows", {"width": norm(tr, fin, "w", 0), "height": norm(tr, fin, "h", 1),
                                                         "strength": [(x["t"], x["mean"] / m) for x in tr]}, APPLE["results"])
        tr, fin2, m = track(f"{out}/retype", box, (cx - 40, ptop + 24, cx + 40, ptop + 60), f"{out}/results")
        ws = [x["w"] for x in tr if x["w"]]
        print(f"\n== next key while the panel is up: width {min(ws)}..{max(ws)} px (must not move), height {tr[0]['h']} -> {fin2[1]} px, "
              f"seen in {sum(1 for x in tr if x['w'])} of {len(tr)} frames")
    for n, label in (("close", "closes"), ("appsclose", "Apps closes")):
        if has(n):
            y = top + 20 if n == "close" else round(H * .157) + 20
            before, final = lum(f"{out}/{n}/before.png"), lum(f"{out}/{n}/final.png")
            sl = (slice(y, y + 40), slice(cx + 60, cx + 160))
            span = (before[sl] - final[sl]).mean()
            res[n] = compare(label, {"strength": [(t, float((lum(f)[sl] - final[sl]).mean() / span)) for t, f in frames(f"{out}/{n}")]}, APPLE["close"])
    if has("think"):
        d = f"{out}/think"
        blank = lum(f"{out}/open/before.png") if has("open") else lum(f"{out}/results/before.png")
        rows = []
        for t, f in frames(d):
            o = outline(lum(f), blank, (cx - 300, top, cx + 300, H - 60))
            if o and o[2]:
                rows.append((t, o[1] - o[0], o[2] - top))
        # the capsule is the shortest state; the card starts when the height leaves it for good
        hs = np.array([r[2] for r in rows])
        low = int(np.argmin(hs))
        start = max(i for i in range(len(hs)) if hs[i] <= hs[low] + 2)
        pillw = max(r[1] for r in rows[:4])
        print(f"\nthinking capsule {rows[low][1]} x {hs[low]} px, card {rows[-1][1]} x {hs[-1]} px, pill {pillw} px")
        res["think"] = compare("pill shrinks to the thinking capsule (width / pill width)",
                               {"width": [(r[0], r[1] / pillw) for r in rows[:start + 1]]}, APPLE["think"])
        t0 = rows[start][0]
        res["answer"] = compare("capsule grows into the card", {"width": [(r[0] - t0, r[1] / rows[-1][1]) for r in rows[start:]],
                                                               "height": [(r[0] - t0, r[2] / rows[-1][2]) for r in rows[start:]]}, APPLE["answer"])
    if has("apps"):
        atop = round(H * .157)
        ptop = atop + 97
        tr, fin, m = track(f"{out}/apps", (cx - 480, ptop + 180, cx + 480, ptop + 200), (cx + 60, atop + 20, cx + 160, atop + 60))
        res["apps"] = compare("Apps opens (panel)", {"width": norm(tr, fin, "w", 0), "strength": [(x["t"], x["mean"] / m) for x in tr]}, APPLE["apps"])
    json.dump(res, open(f"{out}/motion.json", "w"), indent=1)
    print("\nsummary (largest difference, rms, time error in ms):")
    for k, v in res.items():
        print(f"  {k}: " + ", ".join(f"{m} {x['max']}/{x['rms']}/{x['ms']}" for m, x in v.items()))


def run(a):
    out = os.path.realpath(a.out)
    os.makedirs(out, exist_ok=True)
    W, H = map(int, a.size.split("x"))
    json.dump([W, H], open(f"{out}/size.json", "w"))
    pic = os.path.realpath(a.picture) if a.picture else f"{out}/checker.png"
    if not a.picture:
        from PIL import Image
        y, x = np.mgrid[0:H, 0:W]
        Image.fromarray(np.where((x + y) % 2, 220, 100).astype(np.uint8)).convert("RGB").save(pic)
    fi = f"{os.path.realpath(a.build)}/bin/shelf-fakeinput"
    if not os.path.exists(fi):
        subprocess.run(["bash", f"{HERE}/fakeinput/build.sh", fi], check=True, stdout=subprocess.DEVNULL)
    js = f"{out}/cover.js"
    with open(js, "w") as f:   # a window of the shell's size under the bars, not a full-screen one (that hides them)
        f.write('for (const w of workspace.windowList()) if (w.caption === "center backdrop") { const g = w.output.geometry; '
                'w.frameGeometry = {x: g.x, y: g.y, width: g.width, height: g.height}; }')
    k = "gdbus call --session --dest org.kde.KWin --object-path"
    cmd = (f"/usr/lib/qt6/bin/qml '{HERE}/center-backdrop.qml' -- '{pic}' & sleep 2.5; "
           f"ID=$({k} /Scripting --method org.kde.kwin.Scripting.loadScript '{js}' cover | tr -dc 0-9); "
           f"{k} /Scripting/Script$ID --method org.kde.kwin.Script.run >/dev/null; sleep 1; "
           f"'{sys.executable}' '{os.path.abspath(__file__)}' inside '{out}' --slow {a.slow} --only {a.only}")
    env = dict(os.environ, SHOT_W=str(W), SHOT_H=str(H), SHOT_APP_CMD=cmd, SHOT_APP_WAIT="900", SHOT_APP_EXITS="1",
               CENTER_FAKEINPUT=fi, SHELF_MOTION_SLOW=str(a.slow), JARVIS_MOCK_DELAY=str(0.25 * a.slow),
               SHELL_WRAP=f"bash {HERE}/jarvis-wrap.sh")
    if a.assets:
        env["SHELF_ASSETS"] = a.assets
    subprocess.run(["bash", f"{HERE}/kwin-shot.sh", a.build, f"{out}/kwin", ("dark" if a.dark else "light") + "-run-center"], env=env)
    log = f"{out}/kwin/run-{'dark' if a.dark else 'light'}-run-center.log"
    print(open(log).read())
    if not a.picture:
        report(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for n in ("run", "inside"):
        p = sub.add_parser(n)
        if n == "run":
            p.add_argument("build")
        p.add_argument("out")
        p.add_argument("--slow", type=float, default=8)
        p.add_argument("--only", default="open,results,close,think,apps")
        p.add_argument("--picture")
        p.add_argument("--dark", action="store_true")
        p.add_argument("--size", default="1408x1080")
        p.add_argument("--assets")
    sub.add_parser("report").add_argument("out")
    a = ap.parse_args()
    {"run": run, "inside": inside, "report": lambda a: report(a.out)}[a.cmd](a)


if __name__ == "__main__":
    main()
