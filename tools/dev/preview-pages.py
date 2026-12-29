#!/usr/bin/env python3
"""Pages dragged from one Preview window into another: a copy, one undo step there, nothing written before a save.
Run like textedit-e2e.py. Needs pdftotext."""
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
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL, SHIFT = 29, 42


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


def cmd(key, *more):
    ui.pointer("keydown", CTRL, *[v for m in more for v in ("keydown", m)], "key", key, *[v for m in more for v in ("keyup", m)], "keyup", CTRL)
    time.sleep(0.8)


def caption(name):
    return ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('%s')) print(w.caption)" % name)


def front(name):
    ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('%s')) { workspace.activeWindow = w; break }" % name)
    time.sleep(0.6)


docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
meet, course = docs / "Meet.pdf", docs / "Course.pdf"
meet.write_bytes(pdf(["Entry", "Schedule", "Results"], "0.2 0.5 1"))
course.write_bytes(pdf(["Map", "Parking"], "1 0.6 0.1"))
before = {f: f.read_bytes() for f in (meet, course)}
ui.hold_pointer()
apps = []
for f, x in ((meet, 20), (course, 730)):
    apps.append(subprocess.Popen(["shelf-preview", str(f)], stdout=open(f"{ui.OUT}/{f.stem}-{mode}.log", "w"), stderr=subprocess.STDOUT))
    ui.window(f.name, 20)
    time.sleep(1)
    ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes('%s')) w.frameGeometry = {x: %d, y: 50, width: 690, height: 740}" % (f.name, x))
time.sleep(1.5)
A, B = ui.window(meet.name), ui.window(course.name)


def spot(win, page):
    return win[0] + 100, win[1] + 100 + 150 * page


def drag(a, b, shot=None):
    (x, y), (tx, ty) = a, b
    p = subprocess.Popen([f"{ui.BUILD}/bin/shelf-fakeinput", *map(str, ["move", x - 2, y, "wait", 100, "move", x, y, "wait", 150, "down", "wait", 200,
                          *[v for i in range(1, 25) for v in ("move", x + (tx - x) * i / 24, y + (ty - y) * i / 24, "wait", 30)], "wait", 2500 if shot else 400, "up"])])
    if shot:
        time.sleep(2.2)
        ui.capture(shot)       # while the button is down
    p.wait()
    time.sleep(2)


def pages(name):
    """how many pages the window of that file lists"""
    d = a11y.Atspi.get_desktop(0)
    for i in range(d.get_child_count()):
        a = d.get_child_at_index(i)
        rows = list(a11y.walk(a)) if a and "review" in (a.get_name() or "") else []
        if any(name in n for _, r, n, _, _ in rows):
            return len([n for _, r, n, _, _ in rows if n.startswith("Page ") and r == "list item"])
    return -1


ui.check("both are open", (pages(meet.name), pages(course.name)) == (3, 2), (pages(meet.name), pages(course.name)))
front(meet.name)
ui.click(*spot(A, 0))
ui.pointer("keydown", CTRL, "move", *spot(A, 1), "wait", 80, "click", "keyup", CTRL)     # Entry and Schedule
time.sleep(0.6)
drag(spot(A, 0), (B[0] + 100, B[1] + 70), None)
ui.capture(f"pages-dropped-{mode}")
ui.check("two pages more in the other window", ui.wait_for(lambda: pages(course.name) == 4, 5), pages(course.name))
ui.check("the first window keeps them, unchanged", pages(meet.name) == 3 and "Edited" not in caption(meet.name), caption(meet.name))
ui.check("nothing is written yet", all(f.read_bytes() == b for f, b in before.items()))
front(course.name)
cmd(44)
ui.check("one Cmd+Z takes both back", ui.wait_for(lambda: pages(course.name) == 2, 5) and "Edited" not in caption(course.name), (pages(course.name), caption(course.name)))
cmd(44, SHIFT)
ui.check("and Redo brings them again", ui.wait_for(lambda: pages(course.name) == 4, 5), pages(course.name))
cmd(31)
ui.check("saved", ui.wait_for(lambda: course.read_bytes() != before[course], 10))
time.sleep(1)
ui.check("in the file, in order", words(course) == ["Entry", "Schedule", "Map", "Parking"], words(course))
ui.check("the first file is as it was", meet.read_bytes() == before[meet])

# the other way, and an undo of its own there
front(course.name)
B = ui.window(course.name)
drag(spot(B, 2), (A[0] + 100, A[1] + 70), f"pages-dragged-{mode}")
ui.check("back the other way", ui.wait_for(lambda: pages(meet.name) == 4, 5) and pages(course.name) == 4, (pages(meet.name), pages(course.name)))
front(meet.name)
cmd(44)
ui.check("its own undo", ui.wait_for(lambda: pages(meet.name) == 3, 5) and pages(course.name) == 4, (pages(meet.name), pages(course.name)))
# within one window pages still move
drag(spot(A, 0), (A[0] + 100, A[1] + 100 + 150 * 1 + 60))
cmd(31)
ui.wait_for(lambda: meet.read_bytes() != before[meet], 8)
ui.check("in its own list a page moves", words(meet) == ["Schedule", "Entry", "Results"], words(meet))
for a in apps:
    a.terminate()
log = "".join(Path(f"{ui.OUT}/{f.stem}-{mode}.log").read_text(errors="replace") for f in (meet, course))
ui.check("no timeout between the windows", "timeout" not in log, log[-400:])
ui.finish()
