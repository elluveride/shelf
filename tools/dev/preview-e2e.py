#!/usr/bin/env python3
"""Preview with PDFs in a nested session: the password sheet, a page dragged to another place, a form filled in and saved.
Run like textedit-e2e.py. Needs qpdf on PATH."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL = 29


def pdf(objs):
    out, off = b"%PDF-1.7\n", []
    for i, o in enumerate(objs, 1):
        off.append(len(out))
        out += b"%d 0 obj\n" % i + o + b"\nendobj\n"
    x = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1) + b"".join(b"%010d 00000 n \n" % o for o in off)
    return out + b"trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, x)


def st(s):
    return b"<</Length %d>>stream\n%s\nendstream" % (len(s), s)


def text(pdf_file):
    return subprocess.run(["pdftotext", "-layout", str(pdf_file), "-"], capture_output=True, text=True).stdout


W = b"<</Type/Annot/Subtype/Widget/F 4/P 3 0 R/MK<</BC[0 0 0]>>"
page = b"<</Type/Page/Parent 2 0 R/MediaBox[0 0 306 396]/Resources<</Font<</F 4 0 R>>>>"
objs = [b"<</Type/Catalog/Pages 2 0 R/AcroForm<</Fields[6 0 R 7 0 R]/DR<</Font<</Helv 4 0 R>>>>/DA(/Helv 12 Tf 0 g)>>>>",
        b"<</Type/Pages/Count 3/Kids[3 0 R 8 0 R 10 0 R]>>", page + b"/Contents 5 0 R/Annots[6 0 R 7 0 R]>>",
        b"<</Type/Font/Subtype/Type1/BaseFont/Helvetica/Encoding/WinAnsiEncoding>>",
        st(b"BT /F 22 Tf 30 340 Td (Meet Entry Form) Tj /F 12 Tf 0 -50 Td (Name) Tj 0 -40 Td (Event) Tj ET"),
        W + b"/FT/Tx/T(name)/Rect[90 282 270 304]/DA(/Helv 12 Tf 0 g)>>", W + b"/FT/Tx/T(event)/Rect[90 242 270 264]/DA(/Helv 12 Tf 0 g)>>",
        page + b"/Contents 9 0 R>>", st(b"BT /F 30 Tf 30 340 Td (Schedule) Tj ET"), page + b"/Contents 11 0 R>>", st(b"BT /F 30 Tf 30 340 Td (Course Map) Tj ET")]
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
plain, locked = docs / "plain.pdf", docs / "Entry Form.pdf"
plain.write_bytes(pdf(objs))
subprocess.run(["qpdf", "--encrypt", "--user-password=relay", "--owner-password=x", "--bits=256", "--", str(plain), str(locked)], check=True)

app = subprocess.Popen(["shelf-preview", str(locked)])
ui.hold_pointer()
time.sleep(3)
ui.capture(f"preview-password-{mode}")
ui.type_text("wrong")
ui.key(ui.RETURN)
time.sleep(1.2)
ui.capture(f"preview-password-wrong-{mode}")
ui.type_text("relay")
ui.key(ui.RETURN)
g = ui.window("Entry Form.pdf")
ui.check("opens with the right password", g is not None, g)
time.sleep(1.5)
ui.check("window in front", "preview" in ui.active_window(), ui.active_window())

# the form: click into the first field, type, Tab, type
cx = g[0] + 205 + (g[2] - 205) / 2
scale = (g[3] - 53) / 396
fx, fy = cx + (180 - 153) * scale, g[1] + 53 + (396 - 293) * scale
ui.click(fx, fy)
ui.type_text("Taylor")
ui.key(ui.TAB)
ui.type_text("mile")
ui.capture(f"preview-form-{mode}")
ui.key(ui.RETURN)

# the third thumbnail dragged above the first
tx = g[0] + 100
pitch = json.load(open(Path(__file__).resolve().parents[2] / "design/tokens.json"))["metrics"]["preview"]["thumbPitch"]
third = g[1] + 60 + 2 * pitch + pitch / 2
ui.pointer("move", tx, third, "wait", 100, "down", "wait", 100,
           *[v for i in range(1, 16) for v in ("move", tx, third + (g[1] + 66 - third) * i / 15, "wait", 40)], "wait", 300, "up")
time.sleep(1)
ui.capture(f"preview-arranged-{mode}")
before = locked.read_bytes()
ui.pointer("keydown", CTRL, "key", 31, "keyup", CTRL)
time.sleep(2)
ui.check("saved", locked.read_bytes() != before)
subprocess.run("printf relay | qpdf --password-file=- --decrypt '%s' '%s'" % (locked, docs / "check.pdf"), shell=True)
out = text(docs / "check.pdf")
ui.check("form is in the file", "Taylor" in out and "mile" in out, out.split())
ui.check("the page moved", out.index("Course") < out.index("Meet") < out.index("Schedule"))
ui.check("still encrypted", subprocess.run(["qpdf", "--requires-password", str(locked)]).returncode == 0)
ui.capture(f"preview-saved-{mode}")
app.terminate()
ui.finish()
