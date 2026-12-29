#!/usr/bin/env python3
"""IDEA2.0 12.2 as pass or fail per surface, against Apple's stills in design/reference-pack/web/27 (the approved pictures):
  solid colours   delta E 2000 of at most 1.5, sampled in the same places of the same windows, both at 2x
  glass           over the still's own wallpaper: on average at most 4 of 255 levels, 99th percentile at most 16
                  (the places of desktop-shading.py and center-shading.py)

    fidelity.py run BUILD OUT        shoot everything, then report (about 6 minutes)
    fidelity.py report OUT           judge what is there; exit 1 = something fails that fidelity.json doesn't explain
    fidelity.py shoot BUILD OUT      only the windows and menus, for fidelity-layout.py (about 2 minutes)
    fidelity.py pairs OUT            Apple | Shelf per window with the sampled places, OUT/pair-*.png, to look at

Places and known differences: fidelity.json. OUT holds pictures with Apple's stills in them: keep it out of git."""
import argparse
import importlib.util
import json
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "../../design/reference-pack/web/27")
SPEC = json.load(open(os.path.join(HERE, "fidelity.json")))
MARGIN = (112, 76)             # a window's corner in its still, px at 2x
AT = (20, 40)                  # and on Shelf's display, pt
DELTA, MEAN, P99 = 1.5, 4, 16


# ---- colour
def lab(rgb):
    c = np.asarray(rgb, float) / 255
    c = np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
    xyz = c @ np.array([[.4124564, .2126729, .0193339], [.3575761, .7151522, .1191920], [.1804375, .0721750, .9503041]]) / (.95047, 1, 1.08883)
    f = np.where(xyz > (6 / 29) ** 3, np.cbrt(xyz), xyz / (3 * (6 / 29) ** 2) + 4 / 29)
    return 116 * f[1] - 16, 500 * (f[0] - f[1]), 200 * (f[1] - f[2])


def delta_e(a, b):
    """CIEDE2000 of two sRGB colours (Sharma, Wu, Dalal 2005)"""
    return delta_lab(lab(a), lab(b))


def delta_lab(p, q):
    (l1, a1, b1), (l2, a2, b2) = p, q
    cm = (np.hypot(a1, b1) + np.hypot(a2, b2)) / 2
    g = .5 * (1 - np.sqrt(cm ** 7 / (cm ** 7 + 25. ** 7)))
    a1, a2 = a1 * (1 + g), a2 * (1 + g)
    c1, c2 = np.hypot(a1, b1), np.hypot(a2, b2)
    h1, h2 = np.degrees(np.arctan2(b1, a1)) % 360, np.degrees(np.arctan2(b2, a2)) % 360
    dh = 0 if c1 * c2 == 0 else (h2 - h1 + 180) % 360 - 180
    hm = h1 + h2 if c1 * c2 == 0 else (h1 + dh / 2) % 360
    dl, dc, dhh = l2 - l1, c2 - c1, 2 * np.sqrt(c1 * c2) * np.sin(np.radians(dh / 2))
    lm, cm = (l1 + l2) / 2, (c1 + c2) / 2
    t = 1 - .17 * np.cos(np.radians(hm - 30)) + .24 * np.cos(np.radians(2 * hm)) + .32 * np.cos(np.radians(3 * hm + 6)) - .20 * np.cos(np.radians(4 * hm - 63))
    sl = 1 + .015 * (lm - 50) ** 2 / np.sqrt(20 + (lm - 50) ** 2)
    sc, sh = 1 + .045 * cm, 1 + .015 * cm * t
    rt = -2 * np.sqrt(cm ** 7 / (cm ** 7 + 25. ** 7)) * np.sin(np.radians(60 * np.exp(-((hm - 275) / 25) ** 2)))
    return float(np.sqrt((dl / sl) ** 2 + (dc / sc) ** 2 + (dhh / sh) ** 2 + rt * dc / sc * dhh / sh))


# ---- pictures
def still(name):
    """the file of a still: a name out of the 512 Pixels set, or a path from REF"""
    return f"{REF}/{name}" if "/" in name else f"{REF}/27-Golden-Gate-{name}.png"


def apple(name):
    w = SPEC["windows"][name]
    x, y = w.get("corner", MARGIN)
    return np.asarray(Image.open(still(w["still"])).convert("RGB"))[y:, x:]


def shelf(out, name):
    return np.asarray(Image.open(f"{out}/window-{name}.png").convert("RGB"))


def sample(im, place, ink=False):
    """median colour of [x, y, w, h] pt and whether it is one colour; ink: the purest pixels of text there"""
    x, y, w, h = (round(v * 2) for v in place)
    px = im[y:y + h, x:x + w].reshape(-1, 3).astype(float)
    if ink:
        ground = np.median(px, 0)
        away = np.abs(px - ground).sum(1)
        px = px[away >= np.quantile(away, .99)]
    c = np.median(px, 0)
    return c, ink or np.abs(px - c).max(1).mean() < 2.5


def windows(out):
    """inside the nested session"""
    sys.path.insert(0, HERE)
    import dbus
    import uidrive as ui
    mode = os.environ["FIDELITY_MODE"]
    os.makedirs(os.environ["HOME"], exist_ok=True)
    for d in ("Desktop", "Documents", "Downloads", "Movies", "Music", "Pictures", "Public"):
        os.makedirs(f"{os.environ['HOME']}/{d}", exist_ok=True)
    with open(os.environ["HOME"] + "/crazy.txt", "w") as f:
        f.write("Here's to the crazy ones.")
    Image.new("RGB", (600, 800), (255, 255, 255)).save(os.environ["HOME"] + "/page.png")
    with open(os.environ["HOME"] + "/Here's to the Crazy Ones.rtf", "w") as f:
        f.write(r"{\rtf1\ansi{\fonttbl{\f0 Helvetica;}}\f0\fs24 Here\'92s to the crazy ones.}")
    os.makedirs(os.environ["XDG_DATA_HOME"] + "/applications", exist_ok=True)
    with open(os.environ["XDG_DATA_HOME"] + "/applications/notes.desktop", "w") as f:
        f.write("[Desktop Entry]\nType=Application\nName=Notes\nExec=true\nIcon=org.shelf.textedit\n")
    ui.hold_pointer()
    time.sleep(4)
    subprocess.run(["kscreen-doctor", "output.1.scale.2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    time.sleep(3)

    def screens(window):
        for screen, x in SPEC["screens"].items():
            if x["with"] != window or mode != x.get("mode", "light"):
                continue
            if window:                     # out of the way of what is shot
                ui.kwin_js(f"const w = workspace.activeWindow; w.frameGeometry = {{x: {x['x']}, y: {AT[1]}, width: w.width, height: w.height}};")
            if x["call"] and x["call"][0] == "notify":
                subprocess.run(["notify-send", "-a", "Finder", "-i", "org.shelf.finder", *x["call"][1:]], check=True)
            elif x["call"] and x["call"][0] == "center":     # the notifications of Apple's still, then Notification Center
                for app, *text in x["call"][1:]:
                    subprocess.run(["notify-send", "-a", app, "-i", "org.shelf.finder", *text], check=True)
                time.sleep(8)                                # their banners are gone
                ui.shell("ToggleNotificationCenter")
            elif x["call"]:
                ui.shell(*x["call"])
            time.sleep(2)
            ui.capture(f"screen-{screen}")
            ui.shell("CloseAll")
            time.sleep(1)

    screens("")
    for name, w in SPEC["windows"].items():
        if w["mode"] != mode:
            continue
        p = None
        if w["app"].startswith("dev:"):
            dev = dbus.Interface(dbus.SessionBus().get_object("org.shelf.Shell", "/Dev", introspect=False), "org.shelf.ShellDev")
            dev.Open(w["app"][4:])
        else:
            p = subprocess.Popen(["bash", "-c", f"exec {ui.BUILD}/bin/{w['app']}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(4)
        size = w["size"]
        g = json.loads(ui.kwin_js(f"const w = workspace.activeWindow; w.frameGeometry = {{x: {AT[0]}, y: {AT[1]}, width: {size[0]}, height: {size[1]}}};"
                                  "print(JSON.stringify([w.resourceClass, w.caption]))").splitlines()[-1])
        ui.move(1380, 860, 1.6)
        im = Image.open(ui.capture("fidelity-screen")).convert("RGB")
        im.crop((AT[0] * 2, AT[1] * 2, (AT[0] + size[0]) * 2, (AT[1] + size[1]) * 2)).save(f"{out}/window-{name}.png")
        print("shot", name, g, im.size, flush=True)
        screens(name)
        if p:
            p.kill()
            p.wait()
        else:
            dev.Close()
        time.sleep(1)


def tool(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), f"{HERE}/{name}.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


GLASS = [("light", "desktop-shading", "light"), ("dark", "desktop-shading", "dark"), ("light", "center-shading", "centre")]


def run(a):
    out = os.path.realpath(a.out)
    os.makedirs(out, exist_ok=True)
    for mode in ("light", "dark"):
        env = dict(os.environ, SHOT_W="2816", SHOT_H="1762", FIDELITY_MODE=mode, SHELL_WRAP="env SHELF_DEV_INPUT=1", SHOT_APP_EXITS="1", SHOT_APP_WAIT="400",
                   UIDRIVE_BUILD=os.path.realpath(a.build), UIDRIVE_OUT=out, SHOT_APP_CMD=f"'{sys.executable}' '{HERE}/fidelity.py' windows '{out}'")
        env.setdefault("SHOT_SHELLCONF", "[Scroll]\\nbars=scrolling")   # the stills are from a Mac with a trackpad: no scroll bars at rest
        env.setdefault("SHELF_ASSETS", os.path.expanduser("~/.local/share/shelf/apple-assets"))
        subprocess.run(["bash", f"{HERE}/kwin-shot.sh", a.build, f"{out}/kwin", f"{mode}-run-fidelity", "--", "--demo"], env=env)
    if a.cmd == "shoot":
        return 0
    for mode, name, folder in GLASS:
        subprocess.run([sys.executable, f"{HERE}/{name}.py", "run", a.build, f"{out}/{folder}", *["--dark"][:mode == "dark"]], stdout=subprocess.DEVNULL)
    return report(a)


def report(a):
    meant, known, bad, ok = SPEC["meant"], SPEC["open"], [], 0

    def verdict(surface, good, text):
        nonlocal ok
        why = meant.get(surface) or known.get(surface)
        print(f"{'pass ' if good else 'meant' if surface in meant else 'FAIL '}  {surface:<44} {text}{'' if good or not why else '   ' + why}")
        ok += good
        if not good and not why:
            bad.append(surface)

    print(f"solid colours: delta E 2000 of at most {DELTA}")
    for name, w in SPEC["windows"].items():
        if not os.path.exists(f"{a.out}/window-{name}.png"):
            verdict(name, False, "no picture of Shelf's window")
            continue
        theirs, ours = apple(name), shelf(a.out, name)
        for place, at in w["places"].items():
            ink = place.startswith("label")
            (p, flat), (q, flat2) = sample(theirs, at[:4], ink), sample(ours, at[-4:], ink)
            d = delta_e(p, q)
            note = "" if flat and flat2 else "   (not one colour " + ("in the still" if not flat else "on Shelf") + ")"
            verdict(f"{name}: {place}", bool(d <= DELTA and flat and flat2), f"{d:5.1f}   {p.astype(int)} {q.astype(int)}{note}")
    print(f"glass: mean of at most {MEAN} levels, 99th percentile of at most {P99}")
    for mode, name, folder in GLASS:
        stdout, sys.stdout = sys.stdout, open(os.devnull, "w")
        try:
            found = tool(name).report(argparse.Namespace(out=f"{a.out}/{folder}", dark=mode == "dark"))
        except FileNotFoundError:
            found = {name: None}
        finally:
            sys.stdout = stdout
        for s, d in found.items():
            if d is None:
                verdict(f"{mode} {s}", False, "no picture")
                continue
            m, p = d.mean(), np.percentile(d, 99)
            verdict(f"{mode} {s}", bool(m <= MEAN and p <= P99), f"mean {m:4.1f}, p99 {p:4.0f}")
    print(f"RESULT {'ok' if not bad else 'FAILED: ' + ', '.join(bad)} ({ok} pass)")
    return bool(bad)


def pairs(a):
    for name, w in SPEC["windows"].items():
        if not os.path.exists(f"{a.out}/window-{name}.png"):
            continue
        s = shelf(a.out, name)
        t = apple(name)[:s.shape[0], :s.shape[1]]
        im = Image.new("RGB", (t.shape[1] + s.shape[1] + 20, s.shape[0]), (200, 0, 200))
        im.paste(Image.fromarray(t), (0, 0))
        im.paste(Image.fromarray(s), (t.shape[1] + 20, 0))
        d = ImageDraw.Draw(im)
        for at in w["places"].values():
            for (x, y, ww, h), off in ((at[:4], 0), (at[-4:], t.shape[1] + 20)):
                d.rectangle((x * 2 + off - 2, y * 2 - 2, (x + ww) * 2 + off + 1, (y + h) * 2 + 1), outline=(255, 0, 255), width=2)
        im.save(f"{a.out}/pair-{name}.png")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=("run", "shoot", "report", "pairs", "windows"))
    ap.add_argument("where", nargs="+")
    a = ap.parse_args()
    a.out, a.build = a.where[-1], a.where[0]
    if a.cmd == "windows":
        return windows(a.out)
    return {"run": run, "shoot": run, "report": report, "pairs": pairs}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
