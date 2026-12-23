#!/usr/bin/env python3
"""A signature in Preview by hand: drawn with the pointer, put on a PDF page, moved, made bigger, saved; then used again.
Run like textedit-e2e.py. Needs qpdf and pdftoppm."""
import math
import os
import stat
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL = 29
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
form = docs / "Permission Slip.pdf"
objs = [b"<</Type/Catalog/Pages 2 0 R>>", b"<</Type/Pages/Count 1/Kids[3 0 R]>>",
        b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Resources<</Font<</F 4 0 R>>>>/Contents 5 0 R>>", b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"]
text = b"BT /F 26 Tf 60 700 Td (Permission Slip) Tj /F 13 Tf 0 -40 Td (I will be at the meet on Saturday.) Tj ET 60 200 m 360 200 l S"
objs.append(b"<</Length %d>>stream\n%s\nendstream" % (len(text), text))
out, table = b"%PDF-1.7\n", b""
for i, o in enumerate(objs, 1):
    table += b"%010d 00000 n \n" % len(out)
    out += b"%d 0 obj\n%s\nendobj\n" % (i, o)
form.write_bytes(out + b"xref\n0 6\n0000000000 65535 f \n" + table + b"trailer\n<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % len(out))


def page():
    subprocess.run(["pdftoppm", "-r", "72", "-png", "-singlefile", str(form), str(docs / "page")], check=True)
    return Image.open(docs / "page.png").convert("RGB").copy()


def ink(a, b):
    return ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 40 else 0).getbbox()


empty = page()
log = open(f"{ui.OUT}/signature-{mode}.log", "w")
app = subprocess.Popen(["shelf-preview", "--markup", str(form)], stdout=log, stderr=log)
ui.hold_pointer()
g = ui.window("Permission Slip", 20)
time.sleep(2)
ui.capture(f"signature-0-{mode}")
sign = (586, 74)      # the button in the Markup toolbar and the page's edges, in the window as it opens at 1440x900
left, right, top = g[0] + 412, g[0] + 893, g[1] + 97
ui.click(g[0] + sign[0], g[1] + sign[1], 0.8)
ui.capture(f"signature-1-menu-{mode}")
ui.key(ui.DOWN)
ui.key(ui.RETURN, 1.2)
d = ui.window("Create Signature", 5)
ui.check("the drawing sheet opens", d is not None, d)
ui.capture(f"signature-2-sheet-{mode}")
if d:
    cx, cy = d[0] + 60, d[1] + 130
    steps = [v for i in range(90) for v in ("move", cx + i * 3.6, cy + 34 * math.sin(i / 5) * (1 - i / 140), "wait", 8)]
    ui.pointer("move", cx, cy, "wait", 80, "down", *steps, "up", "wait", 80,
               "move", cx + 20, cy + 45, "down", *[v for i in range(30) for v in ("move", cx + 20 + i * 10, cy + 45 - i / 3, "wait", 8)], "up")
    time.sleep(0.5)
    ui.capture(f"signature-3-drawn-{mode}")
    ui.key(ui.RETURN, 1.5)
ui.check("Return takes it", ui.window("Create Signature", 0.5) is None)
store = home / ".local/share/shelf/preview/signatures.json"
ui.check("kept, for the owner only", store.exists() and stat.S_IMODE(store.stat().st_mode) == 0o600 and stat.S_IMODE(store.parent.stat().st_mode) == 0o700)
ui.capture(f"signature-4-placed-{mode}")
SAVE = ("keydown", CTRL, "key", 31, "keyup", CTRL)
ui.pointer(*SAVE)
time.sleep(2)
one = page()
box = ink(empty, one)
ui.check("saved into the PDF", box is not None, box)
if box:
    k = (right - left) / 612
    at = lambda x, y: (left + x * k, top + y * k)  # noqa: E731
    mx, my = at((box[0] + box[2]) / 2, (box[1] + box[3]) / 2)
    tx, ty = at(210, 575)
    ui.pointer("move", mx, my, "wait", 100, "down", *[v for i in range(1, 21) for v in ("move", mx + (tx - mx) * i / 20, my + (ty - my) * i / 20, "wait", 15)], "up")
    time.sleep(0.6)
    ui.capture(f"signature-5-moved-{mode}")
    ui.pointer(*SAVE)
    time.sleep(2)
    two = page()
    b2 = ink(empty, two)
    ui.check("dragged onto the line", b2 is not None and abs((b2[0] + b2[2]) / 2 - 210) < 25 and abs((b2[1] + b2[3]) / 2 - 575) < 25, b2)
    hx, hy = at(b2[2], b2[3])
    ui.pointer("move", hx + 2, hy + 2, "wait", 100, "down", *[v for i in range(1, 16) for v in ("move", hx + 5 * i, hy + 3 * i, "wait", 15)], "up")
    time.sleep(0.6)
    ui.capture(f"signature-6-bigger-{mode}")
    ui.pointer(*SAVE)
    time.sleep(2)
    b3 = ink(empty, page())
    ui.check("bigger by its corner", b3 is not None and b3[2] - b3[0] > (b2[2] - b2[0]) * 1.15 and abs(b3[0] - b2[0]) < 6, (b2, b3))
ui.click(g[0] + sign[0], g[1] + sign[1], 0.8)
ui.capture(f"signature-7-again-{mode}")
ui.key(ui.ESC)
app.terminate()
app.wait(5)
bad = [x for x in open(log.name).read().splitlines() if "rror" in x or "warning" in x.lower()]
ui.check("no errors in the log", not bad, bad[:4])
ui.finish()
