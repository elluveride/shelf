#!/usr/bin/env python3
"""Finder's tags with and without "Differentiate without color", in icons, list and the sidebar, switched while it is open.
  SHOT_APP_CMD='python3 tools/dev/tag-shapes.py dark' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-tags"""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

mode = sys.argv[1] if len(sys.argv) > 1 else "dark"
home, config = Path(os.environ["HOME"]), Path(os.environ["XDG_CONFIG_HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
box = home / "Tags"
box.mkdir(parents=True, exist_ok=True)
for t in ("Red", "Orange", "Yellow", "Green", "Blue", "Purple", "Gray"):
    f = box / f"{t}.txt"
    f.write_text(t)
    os.setxattr(f, "user.xdg.tags", t.encode())
os.setxattr(box / "Red.txt", "user.xdg.tags", b"Red,Blue,Green")
ui.hold_pointer()
finder = subprocess.Popen(["shelf-finder", str(box)])
g = ui.window("org.shelf.finder", 15)
time.sleep(2)


def switch(on):
    conf = config / "shelf/shell.conf"
    text = "\n".join(line for line in (conf.read_text() if conf.exists() else "").splitlines() if "differentiateWithoutColor" not in line and line != "[Accessibility]")
    new = conf.with_name("new")
    new.write_text(text + f"\n[Accessibility]\ndifferentiateWithoutColor={str(on).lower()}\n")
    new.replace(conf)
    time.sleep(1.2)


def shot(name):
    ui.move(5, 890)
    return Image.open(ui.capture(f"tags-{name}-{mode}")).convert("RGB").crop((g[0], g[1], g[0] + g[2], g[1] + g[3]))


plain = shot("round")
switch(True)
shapes = shot("shapes")
ui.check("the dots change while Finder is open", ImageChops.difference(plain, shapes).getbbox() is not None)
ui.pointer("keydown", 125, "key", 3, "keyup", 125)   # Cmd+2: list
time.sleep(1)
shot("shapes-list")
ui.pointer("keydown", 125, "key", 2, "keyup", 125)
time.sleep(1)
switch(False)
time.sleep(2)   # the icon view was made anew
back = ImageChops.difference(plain, shot("round-again")).convert("L").point(lambda v: 255 if v > 24 else 0).getbbox()
ui.check("and back", back is None, back)
finder.terminate()
ui.finish()
