#!/usr/bin/env python3
"""Archive Utility in a nested session: double-click in Finder, the progress window and its cancel button, the password
sheet, a damaged archive. Run like textedit-e2e.py."""
import os
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui

mode = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
docs = home / "Documents"
shutil.rmtree(docs, ignore_errors=True)
docs.mkdir(parents=True)
with zipfile.ZipFile(docs / "Splits.zip", "w") as z:
    z.writestr("one.txt", "1")
    z.writestr("two.txt", "2")
names = lambda: sorted(p.name for p in docs.iterdir())

# double-click in Finder
finder = subprocess.Popen(["shelf-finder", str(docs)])
ui.hold_pointer()
f = ui.window("org.shelf.finder", 12)
time.sleep(1.5)
ui.capture(f"archive-finder-before-{mode}")
sx, sy = f[0] + 280, f[1] + 110
ui.pointer("move", sx, sy, "wait", 100, "click", "wait", 60, "click")
time.sleep(2.5)
ui.check("double-click expands beside the archive", names() == ["Splits", "Splits.zip"], names())
ui.check("contents", sorted(p.name for p in (docs / "Splits").iterdir()) == ["one.txt", "two.txt"] if (docs / "Splits").exists() else False)
ui.capture(f"archive-finder-{mode}")
finder.terminate()
time.sleep(0.5)

# a long one: the window, then Cancel
big = home / "Big"
big.mkdir()
subprocess.run(f"head -c 6000000000 /dev/zero | gzip -1 > '{big}/Race Video.mov.gz'", shell=True)
p = subprocess.Popen(["shelf-archive-utility", str(big / "Race Video.mov.gz")])
w = ui.window("org.shelf.archiveutility", 5)
ui.check("progress window", w is not None, w)
if w:
    ui.capture(f"archive-progress-{mode}")
    ui.click(w[0] + w[2] - 28, w[1] + w[3] - 20 - 11 * 1.4 - 6 - 3)
    try:
        ui.check("Cancel stops it", p.wait(8) == 1)
    except subprocess.TimeoutExpired:
        ui.check("Cancel stops it", False)
    ui.check("and leaves nothing", [x.name for x in big.iterdir()] == ["Race Video.mov.gz"], list(big.iterdir()))
p.kill()
shutil.rmtree(big)

# password
src = home / "src"
src.mkdir()
(src / "Plan.txt").write_text("secret")
subprocess.run(["7z", "a", "-prelay", "-mhe=on", "-bso0", str(docs / "Locked.7z"), "Plan.txt"], cwd=src, check=True)
p = subprocess.Popen(["shelf-archive-utility", str(docs / "Locked.7z")])
time.sleep(2)
ui.type_text("wrong")
ui.key(ui.RETURN)
time.sleep(1.5)
ui.capture(f"archive-password-{mode}")
ui.type_text("relay")
ui.key(ui.RETURN)
ui.check("password opens it", p.wait(8) == 0 and (docs / "Plan.txt").read_text() == "secret", names())

# damaged
(docs / "Broken.zip").write_bytes((docs / "Splits.zip").read_bytes()[:60])
p = subprocess.Popen(["shelf-archive-utility", str(docs / "Broken.zip")])
time.sleep(1.5)
ui.capture(f"archive-damaged-{mode}")
ui.key(ui.RETURN)
ui.check("damaged: says so, makes nothing", p.wait(5) == 1 and names() == ["Broken.zip", "Locked.7z", "Plan.txt", "Splits", "Splits.zip"], names())
ui.finish()
