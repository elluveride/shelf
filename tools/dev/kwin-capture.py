#!/usr/bin/env python3
"""Capture KWin's composited output via org.kde.KWin.ScreenShot2 (IDEA.md 11.2 visual tests).

    kwin-capture.py out.png [--cursor] whole workspace, with the pointer drawn in
    kwin-capture.py --info             compositing type + loaded Shelf plugins
Needs python-dbus and python-pillow. Run inside the same D-Bus session as KWin.
"""
import json
import os
import sys

import dbus


def info() -> dict:
    bus = dbus.SessionBus()
    kwin = bus.get_object("org.kde.KWin", "/KWin")
    out = {}
    try:
        out["supportInformation"] = str(dbus.Interface(kwin, "org.kde.KWin").supportInformation())
    except dbus.DBusException as e:
        out["supportInformation"] = f"error: {e}"
    try:
        eff = dbus.Interface(bus.get_object("org.kde.KWin", "/Effects", introspect=False), "org.kde.kwin.Effects")
        out["shelf-glass loaded"] = bool(eff.isEffectLoaded("shelf-glass"))
        out["shelf-glass supported"] = bool(eff.isEffectSupported("shelf-glass"))
    except dbus.DBusException as e:
        out["effects"] = f"unavailable ({e.get_dbus_name()}): no effects system, i.e. not OpenGL compositing"
    return out


def capture(path: str, cursor: bool = False) -> None:
    from PIL import Image
    bus = dbus.SessionBus()
    shot = dbus.Interface(bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2"), "org.kde.KWin.ScreenShot2")
    r, w = os.pipe()
    meta = shot.CaptureWorkspace({"native-resolution": True, "include-cursor": cursor}, dbus.types.UnixFd(w))
    os.close(w)
    data = b""
    while chunk := os.read(r, 1 << 20):
        data += chunk
    os.close(r)
    width, height, stride = int(meta["width"]), int(meta["height"]), int(meta["stride"])
    # QImage::Format: 4 RGB32 / 5 ARGB32 / 6 ARGB32_Premultiplied are BGRA in memory (little endian);
    # 16 RGBX8888 / 17 RGBA8888 / 18 RGBA8888_Premultiplied are RGBA byte order.
    fmt = int(meta.get("format", 5))
    raw = "RGBA" if fmt in (16, 17, 18) else "BGRA"
    img = Image.frombuffer("RGBA", (width, height), data, "raw", raw, stride, 1)
    img.convert("RGB").save(path)
    print(f"saved {path} {width}x{height} format={fmt}")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--info":
        i = info()
        si = i.pop("supportInformation")
        for line in si.splitlines():
            if any(k in line for k in ("Compositing Type", "OpenGL renderer", "OpenGL version", "Platform:", "decoration", "Plugin:", "Theme:")):
                print("  " + line.strip())
        print(json.dumps(i, indent=1))
    else:
        capture(sys.argv[1] if len(sys.argv) > 1 else "kwin.png", "--cursor" in sys.argv)
