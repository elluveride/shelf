#!/usr/bin/env python3
"""Preview: a PDF, a protected and a damaged one, dragged from Finder into the page list; undone, saved; then Edit > Insert.
Run like textedit-e2e.py. Needs qpdf on PATH."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PLASMA_INTEGRATION_USE_PORTAL="1", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL = 29


def pdf(names, colour):
    kids = " ".join(f"{4 + 2 * i} 0 R" for i in range(len(names)))
    objs = ["<</Type/Catalog/Pages 2 0 R>>", f"<</Type/Pages/Count {len(names)}/Kids[{kids}]>>", "<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>"]
    for i, n in enumerate(names):
        s = f"{colour} rg 0 330 306 66 re f 0 g BT /F 30 Tf 30 280 Td ({n}) Tj ET"
        objs += [f"<</Type/Page/Parent 2 0 R/MediaBox[0 0 306 396]/Resources<</Font<</F 3 0 R>>>>/Contents {5 + 2 * i} 0 R>>", f"<</Length {len(s)}>>stream\n{s}\nendstream"]
    out, off = "%PDF-1.7\n", []
    for i, o in enumerate(objs, 1):
        off.append(len(out))
        out += f"{i} 0 obj\n{o}\nendobj\n"
    x = len(out)
    out += f"xref\n0 {len(objs) + 1}\n0000000000 65535 f \n" + "".join(f"{o:010d} 00000 n \n" for o in off)
    return (out + f"trailer\n<</Size {len(objs) + 1}/Root 1 0 R>>\nstartxref\n{x}\n%%EOF\n").encode()


def words(f):
    return subprocess.run(["pdftotext", "-layout", str(f), "-"], capture_output=True, text=True).stdout.split()


def place(match, x, y, w, h):
    ui.kwin_js("for (const w of workspace.windowList()) if ((w.resourceClass + ' ' + w.caption).includes('%s')) { w.frameGeometry = {x: %d, y: %d, width: %d, height: %d}; break }" % (match, x, y, w, h))


docs, parts = home / "Documents", home / "Parts"
for d in (docs, parts):
    d.mkdir(parents=True, exist_ok=True)
meet = docs / "Meet.pdf"
meet.write_bytes(pdf(["Entry", "Schedule", "Results"], "0.2 0.5 1"))
(parts / "map.pdf").write_bytes(pdf(["Course", "Parking"], "1 0.6 0.1"))
(docs / "Appendix.pdf").write_bytes(pdf(["Appendix"], "0.3 0.8 0.3"))
(parts / "broken.pdf").write_bytes(b"%PDF-1.7 no")
subprocess.run(["qpdf", "--encrypt", "--user-password=relay", "--owner-password=x", "--bits=256", "--", str(parts / "map.pdf"), str(parts / "secret.pdf")], check=True)
before = {f: f.read_bytes() for f in [meet, *parts.iterdir()]}

ui.hold_pointer()
finder = subprocess.Popen(["shelf-finder", str(parts)])
ui.window("org.shelf.finder", 15)
app = subprocess.Popen(["shelf-preview", str(meet)])
ui.window("Meet.pdf", 15)
time.sleep(1.5)
place("org.shelf.finder", 20, 60, 640, 420)
place("Meet.pdf", 700, 60, 720, 720)
time.sleep(1.5)
P, F = ui.window("Meet.pdf"), ui.window("org.shelf.finder")


def title():
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('preview')) print(w.caption)")


def drag(name, onto, hold=None):
    """from Finder to the height `onto` in the page list"""
    box = a11y.find("finder", name + "*")
    ui.check(f"Finder shows {name}", box is not None)
    x, y = F[0] + box[0] + box[2] / 2, F[1] + box[1] + min(box[3] / 2, 30)
    tx, ty = P[0] + 100, P[1] + onto
    ui.pointer("move", x - 2, y, "wait", 100, "move", x, y, "wait", 150, "down", "wait", 200,
               *[v for i in range(1, 25) for v in ("move", x + (tx - x) * i / 24, y + (ty - y) * i / 24, "wait", 30)], "wait", 400, *([] if hold else ["up"]))
    if hold:
        ui.capture(hold)
        ui.pointer("move", tx, ty, "wait", 60, "up")
    time.sleep(2)


def pages(want=0, wait=5):
    """the page list; with `want`, as soon as it has that many"""
    if want:
        ui.wait_for(lambda: len(pages()) == want, wait)
    return [n for _, r, n, _, _ in a11y.walk(a11y.app("review")) if n.startswith("Page ") and r == "list item"]


ui.check("three pages", len(pages(3)) == 3, pages())
drag("map.pdf", 70)
ui.check("two more", len(pages(5)) == 5, pages())
ui.capture(f"preview-insert-{mode}")
ui.check("Finder still has the file", (parts / "map.pdf").exists())
ui.check("nothing is written yet", meet.read_bytes() == before[meet])
ui.pointer("keydown", CTRL, "key", 44, "keyup", CTRL)
time.sleep(1)
ui.check("undone", len(pages(3)) == 3, pages())

drag("broken.pdf", 70)
ui.capture(f"preview-insert-damaged-{mode}")
ui.key(ui.RETURN, 1)
ui.check("a damaged file adds nothing", len(pages(3)) == 3, pages())

drag("secret.pdf", 70)
ui.capture(f"preview-insert-password-{mode}")
ui.type_text("relay")
ui.key(ui.RETURN, 2)
ui.check("a protected one after its password", len(pages(5)) == 5, pages())
ui.check("the window is in front again", ui.wait_for(lambda: "Meet.pdf" in ui.active_window(), 5), ui.active_window())
ui.pointer("keydown", CTRL, "key", 31, "keyup", CTRL)
ui.check("saved", ui.wait_for(lambda: meet.read_bytes() != before[meet], 10), title())
time.sleep(1)
ui.check("in the file, in order", words(meet) == ["Course", "Parking", "Entry", "Schedule", "Results"], words(meet))
ui.check("the other files are as they were", all(f.read_bytes() == b for f, b in before.items() if f != meet))

# Edit > Insert > Page from File…, through the real portal's panel (a new Preview: Qt looks for the portal when it starts)
app.terminate()
app.wait()
portal = subprocess.Popen(["bash", str(Path(__file__).with_name("portal-e2e.sh")), ui.BUILD, "none"], start_new_session=True,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ, PORTAL_LOG="/dev/null"))
VERSION = ["gdbus", "call", "--session", "--dest", "org.freedesktop.portal.Desktop", "--object-path", "/org/freedesktop/portal/desktop",
           "--method", "org.freedesktop.DBus.Properties.Get", "org.freedesktop.portal.FileChooser", "version"]
ui.check("the portal is up", ui.wait_for(lambda: subprocess.run(VERSION, capture_output=True).returncode == 0, 25))
app = subprocess.Popen(["shelf-preview", str(meet)])
ui.window("Meet.pdf", 15)
time.sleep(2)
ui.shell("OpenMenuAt", 3)   # Apple, Preview, File, Edit
time.sleep(1)
ui.type_text("insert")
ui.key(106, 0.8)
ui.capture(f"preview-insert-menu-{mode}")
ui.key(ui.RETURN, 3)
p = ui.window("Insert Page", 8)
ui.capture(f"preview-insert-panel-{mode}")
ui.check("the menu asks for a file", p is not None, ui.active_window())
if p:
    ui.click(p[0] + 230, p[1] + 110)
    ui.click(p[0] + p[2] - 60, p[1] + p[3] - 32, 2.5)
    ui.capture(f"preview-insert-chosen-{mode}")
    ui.pointer("keydown", CTRL, "key", 31, "keyup", CTRL)
    want = ["Course", "Appendix", "Parking", "Entry", "Schedule", "Results"]
    ui.check("the chosen file's page comes after this one", ui.wait_for(lambda: words(meet) == want, 10), words(meet))
app.terminate()
finder.terminate()
os.killpg(portal.pid, 15)
ui.finish()
