#!/usr/bin/env python3
"""Mid-animation evidence: start an action, then capture KWin's composited output as fast as ScreenShot2 allows
and save every frame with its time since the action, plus a contact sheet. Run inside the KWin session's bus
(kwin-shot.sh SHOT_APP_CMD / SHOT_PRE_CMD, or the live session through shelf-devshot-py).

    motion-burst.py OUT_PREFIX [--call 'DEST PATH IFACE.METHOD [ARG...]'] [--cmd 'shell command']
                    [--delay S] [--skip S] [--duration S] [--crop X,Y,W,H] [--probe X,Y,W,H]...

--call is a D-Bus method call (ARG: s:text b:true d:0.5 i:3), --cmd a shell command started without waiting.
--delay waits before the action, --duration is how long to keep capturing after it. --probe prints the mean RGB of
a rectangle per frame (an opacity proxy that shows the curve numerically).
"""
import argparse
import os
import subprocess
import sys
import time

import dbus
from PIL import Image


def parse_arg(a: str):
    t, _, v = a.partition(":")
    return {"s": dbus.String, "b": lambda x: dbus.Boolean(x.lower() in ("1", "true")), "d": lambda x: dbus.Double(float(x)),
            "i": lambda x: dbus.Int32(int(x)), "u": lambda x: dbus.UInt32(int(x))}[t](v)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("prefix")
    ap.add_argument("--call", action="append", default=[])
    ap.add_argument("--cmd")
    ap.add_argument("--delay", type=float, default=0)
    ap.add_argument("--duration", type=float, default=0.6)
    ap.add_argument("--skip", type=float, default=0, help="start capturing this long after the action")
    ap.add_argument("--crop")
    ap.add_argument("--probe", action="append", default=[])
    ap.add_argument("--sheet-cols", type=int, default=4)
    a = ap.parse_args()

    bus = dbus.SessionBus()
    shot = dbus.Interface(bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2"), "org.kde.KWin.ScreenShot2")

    def grab():
        r, w = os.pipe()
        meta = shot.CaptureWorkspace({"native-resolution": True}, dbus.types.UnixFd(w))
        os.close(w)
        data = b""
        while chunk := os.read(r, 1 << 22):
            data += chunk
        os.close(r)
        return meta, data

    grab()   # warm up (first call is slow)
    time.sleep(a.delay)
    t0 = time.monotonic()
    if a.cmd:
        subprocess.Popen(["bash", "-c", a.cmd])
    for c in a.call:
        parts = c.split()
        dest, path, im = parts[0], parts[1], parts[2]
        iface, _, method = im.rpartition(".")
        obj = dbus.Interface(bus.get_object(dest, path, introspect=False), iface)
        getattr(obj, method)(*[parse_arg(x) for x in parts[3:]], ignore_reply=True)
    frames = []
    while time.monotonic() - t0 < a.skip:
        time.sleep(0.005)
    while True:
        t = time.monotonic() - t0
        if t > a.duration:
            break
        meta, data = grab()
        frames.append(((time.monotonic() - t0 + t) / 2, meta, data))   # midpoint of the capture call

    crop = tuple(int(v) for v in a.crop.split(",")) if a.crop else None
    probes = [tuple(int(v) for v in p.split(",")) for p in a.probe]
    imgs = []
    for i, (t, meta, data) in enumerate(frames):
        width, height, stride = int(meta["width"]), int(meta["height"]), int(meta["stride"])
        raw = "RGBA" if int(meta.get("format", 5)) in (16, 17, 18) else "BGRA"
        img = Image.frombuffer("RGBA", (width, height), data, "raw", raw, stride, 1).convert("RGB")
        stats = []
        for (x, y, w, h) in probes:
            mean = img.crop((x, y, x + w, y + h)).resize((1, 1), Image.Resampling.BOX).getpixel((0, 0))
            stats.append("(%d,%d,%d)" % tuple(mean[:3]))
        if crop:
            img = img.crop((crop[0], crop[1], crop[0] + crop[2], crop[1] + crop[3]))
        name = f"{a.prefix}-{i:02d}-{int(t * 1000):04d}ms.png"
        img.save(name, compress_level=1)   # many full-screen frames: speed over size
        imgs.append((t, img))
        print(f"{int(t * 1000):5d} ms  {os.path.basename(name)}  {' '.join(stats)}")
    if imgs:
        cols = a.sheet_cols
        tw = min(480, imgs[0][1].width)
        th = round(imgs[0][1].height * tw / imgs[0][1].width)
        rows = (len(imgs) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * tw, rows * (th + 18)), "white")
        from PIL import ImageDraw
        d = ImageDraw.Draw(sheet)
        for k, (t, img) in enumerate(imgs):
            x, y = (k % cols) * tw, (k // cols) * (th + 18)
            sheet.paste(img.resize((tw, th)), (x, y + 18))
            d.text((x + 4, y + 3), f"{int(t * 1000)} ms", fill="black")
        sheet.save(f"{a.prefix}-sheet.png")
        print(f"sheet {a.prefix}-sheet.png ({len(imgs)} frames)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
