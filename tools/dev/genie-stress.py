#!/usr/bin/env python3
"""shelf-genie robustness: quick minimise/restore toggles, windows closed mid-flight, several at once, a second
screen, a flight whose Space is left. Run inside the nested KWin of kwin-shot.sh (never on the live desktop):

    SHOT_WIDGETS='{"version":1,"widgets":[]}' SHOT_KWIN_ARGS='--output-count 2' SHOT_APP_WAIT=60 \\
    SHOT_APP_CMD='python3 tools/dev/genie-stress.py OUTDIR' tools/dev/kwin-shot.sh build SHOT_OUT dark-run-stress

Every case ends with the same checks: KWin is still the same process, the screen equals a reference capture without
the flight (nothing left behind; menu bar and Dock strips are left out), and KWin has stopped drawing (a flight that
never ends keeps repainting). Writes OUTDIR/results.json, failure captures and prints one line per case.
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import dbus
from PIL import Image, ImageChops

out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
only = sys.argv[2:]
bus = dbus.SessionBus()
KW = "org.kde.KWin"
shot = dbus.Interface(bus.get_object(KW, "/org/kde/KWin/ScreenShot2"), "org.kde.KWin.ScreenShot2")
scripting = dbus.Interface(bus.get_object(KW, "/Scripting", introspect=False), "org.kde.kwin.Scripting")
frames = dbus.Interface(bus.get_object(KW, "/ShelfFrames"), "org.shelf.Frames")
kwin_pid = bus.get_name_owner(KW)
SEL = "const W = n => workspace.windowList().find(w => w.caption == 'gs-' + n);\n"
n_script = 0


def js(code):
    global n_script
    n_script += 1
    f = tempfile.NamedTemporaryFile("w", suffix=".js", delete=False)
    f.write("{\n" + SEL + code + "\n}\n"); f.close()
    sid = scripting.loadScript(f.name, f"gs{os.getpid()}-{n_script}")
    dbus.Interface(bus.get_object(KW, f"/Scripting/Script{sid}", introspect=False), "org.kde.kwin.Script").run()
    os.unlink(f.name)


def grab():
    r, w = os.pipe()
    m = shot.CaptureWorkspace({"native-resolution": True}, dbus.types.UnixFd(w)); os.close(w)
    data = b""
    while chunk := os.read(r, 1 << 22):
        data += chunk
    os.close(r)
    raw = "RGBA" if int(m.get("format", 5)) in (16, 17, 18) else "BGRA"
    return Image.frombuffer("RGBA", (int(m["width"]), int(m["height"])), data, "raw", raw, int(m["stride"]), 1).convert("RGB")


procs = {}


def window(n, x, y, w=600, h=400, color="#ff00ff"):
    q = out / f"w{n}.qml"
    q.write_text(f'import QtQuick\nimport QtQuick.Window\nWindow {{ width: {w}; height: {h}; visible: true; color: "{color}"; '
                 f'title: "gs-{n}"; flags: Qt.Window | Qt.FramelessWindowHint }}\n')
    procs[n] = subprocess.Popen(["/usr/lib/qt6/bin/qml", str(q)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2.0)
    js(f"const w = W({n}); w.frameGeometry = {{x: {x}, y: {y}, width: {w}, height: {h}}}; workspace.activeWindow = w;")
    time.sleep(0.8)


def kill(n):
    procs.pop(n).kill()


def inside(img):   # without menu bar and Dock
    return img.crop((0, 40, img.width, img.height - 110))


def diff(a, b):
    d = ImageChops.difference(inside(a), inside(b)).convert("L").point(lambda v: 255 if v > 12 else 0)
    return d.histogram()[255], d.getbbox()


results = {}


def check(name, reference, settle=1.2, extra=None):
    time.sleep(settle)
    alive = bus.name_has_owner(KW) and bus.get_name_owner(KW) == kwin_pid
    img = grab()
    px, box = diff(img, reference)
    frames.Start(); time.sleep(1.0)
    idle = {str(o["name"]): int(o["frames"]) for o in json.loads(frames.Stop())["outputs"]}
    ok = alive and px == 0 and max(idle.values(), default=0) < 20
    results[name] = {"ok": ok, "kwinAlive": alive, "ghostPixels": px, "ghostBox": box, "framesInIdleSecond": idle, **(extra or {})}
    if px:
        img.save(out / f"{name}-after.png")
    print(f"{'ok  ' if ok else 'FAIL'} {name}: ghost px {px} {box or ''}, frames in an idle second {idle} {extra or ''}", flush=True)
    (out / "results.json").write_text(json.dumps(results, indent=1))


def want(name):
    return not only or name in only


def flicker(n, code, ref_open, dur=0.7):
    """Frames while `code` runs that show the window neither fully there nor... : returns the worst difference from open."""
    js(code)
    t0, worst = time.monotonic(), 0
    while time.monotonic() - t0 < dur:
        worst = max(worst, diff(grab(), ref_open)[0])
    return worst


empty = grab(); time.sleep(0.5); empty = grab()
if want("toggles") or want("undone-at-once"):
    window(0, 300, 150)
    opened = grab()
    if want("undone-at-once"):   # minimised and restored before a frame was drawn: nothing may move
        worst = flicker(0, "const w = W(0); w.minimized = true; w.minimized = false;", opened)
        check("undone-at-once", opened, extra={"worstPixelsOffWhileItRan": worst})
    if want("toggles"):
        for gap in (0.02, 0.06, 0.13, 0.31):
            for i in range(24):
                js(f"const w = W(0); w.minimized = {'true' if i % 2 == 0 else 'false'};")
                time.sleep(gap)
            check(f"24 toggles every {int(gap * 1000)} ms", opened)
    kill(0); time.sleep(1)
if want("closed"):
    for i, (restore, after) in enumerate([(False, 0.05), (False, 0.25), (True, 0.05), (True, 0.25)]):
        window(1, 300, 150)
        if restore:
            js("W(1).minimized = true;"); time.sleep(1.2)
        js(f"W(1).minimized = {'false' if restore else 'true'};"); time.sleep(after)
        kill(1)
        check(f"closed {int(after * 1000)} ms into {'restore' if restore else 'minimise'}", empty)
if want("several"):
    for n, (x, y, c) in enumerate([(60, 80, "#ff0000"), (300, 160, "#00ff00"), (560, 240, "#0000ff"), (780, 320, "#ffff00")]):
        window(10 + n, x, y, color=c)
    opened = grab()
    js("for (const n of [10, 11, 12, 13]) W(n).minimized = true;")
    check("4 windows minimised at once", empty)
    js("for (const n of [10, 11, 12, 13]) W(n).minimized = false;"); time.sleep(0.2)
    js("for (const n of [10, 12]) W(n).minimized = true;"); time.sleep(0.15)
    js("for (const n of [10, 12]) W(n).minimized = false;")
    time.sleep(1); js("for (const n of [10, 11, 12, 13]) workspace.raiseWindow(W(n));")
    check("4 restored, 2 turned around", opened)
    for n in range(10, 14):
        kill(n)
    time.sleep(1)
if want("space"):   # its Space is left mid-flight, and minimised while on another Space
    vdm = dbus.Interface(bus.get_object(KW, "/VirtualDesktopManager"), "org.kde.KWin.VirtualDesktopManager")
    vdm.createDesktop(1, "stress")
    window(2, 300, 150); opened = grab()
    js("W(2).minimized = true;"); time.sleep(0.1)
    js("workspace.currentDesktop = workspace.desktops[1];")
    check("Space left mid-flight", empty, settle=2.5)
    js("workspace.currentDesktop = workspace.desktops[0];"); time.sleep(1.5)
    js("W(2).minimized = false;"); time.sleep(1)
    js("workspace.currentDesktop = workspace.desktops[1];"); time.sleep(1.5)
    js("W(2).minimized = true;")
    check("minimised on another Space", empty, settle=2)
    js("W(2).minimized = false;"); time.sleep(0.3)
    js("workspace.currentDesktop = workspace.desktops[0];")
    check("back on its Space", opened, settle=2)
    kill(2); time.sleep(1)
if want("screen2") and empty.width >= 2 * empty.height * 1.2:
    half = empty.width // 2
    window(3, half + 200, 150); opened = grab()
    mid = []
    js("W(3).minimized = true;"); t0 = time.monotonic()
    while (t := time.monotonic() - t0) < 0.6:
        im = grab(); mid.append((round(t, 3), diff(im.crop((0, 0, half, im.height)), empty.crop((0, 0, half, im.height)))[0]))
        if 0.2 < t < 0.35:
            im.save(out / "screen2-mid.png")
    check("window on screen 2, minimised", empty, extra={"worstPixelsOnScreen1": max(p for _, p in mid)})
    js("W(3).minimized = false;")
    check("window on screen 2, restored", opened)
    js("const w = W(3); w.frameGeometry = {x: %d, y: 150, width: 600, height: 400};" % (half - 300)); time.sleep(0.6)
    opened = grab()
    js("W(3).minimized = true;"); time.sleep(0.25); grab().save(out / "straddle-mid.png")
    check("window across both screens, minimised", empty)
    js("W(3).minimized = false;")
    check("window across both screens, restored", opened)
    kill(3)


def display2(on):   # by name: kscreen-doctor's numbers aren't KWin's order
    subprocess.run(["kscreen-doctor", "output.Virtual-1." + ("enable" if on else "disable")], check=True, stdout=subprocess.DEVNULL, timeout=20)
    if on:
        subprocess.run(["kscreen-doctor", "output.Virtual-0.position.0,0", f"output.Virtual-1.position.{empty.width // 2},0"], check=True, stdout=subprocess.DEVNULL, timeout=20)


if want("turned"):   # closed after it turned round in the middle, once and three times
    for turns in (1, 2, 3):
        for after in (0, 0.08):
            window(4, 300, 150)
            for i in range(turns + 1):
                js(f"W(4).minimized = {'true' if i % 2 == 0 else 'false'};"); time.sleep(0.15)
            time.sleep(after); kill(4)
            check(f"turned round {turns}x, closed {int(after * 1000)} ms later", empty)
if want("unplugged") and empty.width >= 2 * empty.height * 1.2:   # its display goes in the middle of the flight, and comes back
    for turned in (False, True):
        window(5, empty.width // 2 + 200, 150)
        js("W(5).minimized = true;"); time.sleep(0.12)
        if turned:
            js("W(5).minimized = false;"); time.sleep(0.05)
        display2(False); time.sleep(1.5); display2(True); time.sleep(2.5)
        kill(5)
        check(f"display unplugged mid-flight{', after a turn' if turned else ''}", empty, settle=2)
if want("mission"):   # Mission Control: windows close and a display goes while it opens and closes
    accel = dbus.Interface(bus.get_object("org.kde.kglobalaccel", "/component/kwin"), "org.kde.kglobalaccel.Component")
    toggle = lambda: accel.invokeShortcut("Shelf Mission Control")   # noqa: E731
    for name, when in (("opens", (0, 0.05, 0.2)), ("closes", (0, 0.05, 0.15))):
        for t in when:
            for n in (6, 7, 8):
                window(n, 100 + 260 * (n - 6), 120, 400, 300)
            toggle()
            if name == "closes":
                time.sleep(1.5); toggle()
            time.sleep(t)
            kill(6); kill(7)
            if name == "opens":
                time.sleep(0.8); toggle()
            time.sleep(1); kill(8)
            check(f"windows close {int(t * 1000)} ms after Mission Control {name}", empty, settle=2)
    if empty.width >= 2 * empty.height * 1.2:
        for t in (0, 0.1, 0.8):
            toggle(); time.sleep(t); display2(False); time.sleep(1.5); display2(True); time.sleep(2)
            js("for (const s of workspace.screens) print(s.name)")
            if diff(grab(), empty)[0]:   # still open: it closes like any other time
                toggle()
            check(f"display unplugged {int(t * 1000)} ms after Mission Control opens", empty, settle=2.5)
if want("replug") and empty.width >= 2 * empty.height * 1.2:   # the shell's own glass on a display that comes back
    for i in range(30):
        display2(False); time.sleep((0, 0.05, 0.3, 1.5)[i % 4]); display2(True)
        check(f"display 2 back, {i + 1}", empty, settle=3)
bad = [k for k, v in results.items() if not v["ok"]]
print(f"{len(results) - len(bad)} of {len(results)} ok" + (f"; failed: {', '.join(bad)}" if bad else ""))
