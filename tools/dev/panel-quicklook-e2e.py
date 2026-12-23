#!/usr/bin/env python3
"""Space in the Open and Save panels shows Quick Look, through the real portal. Run like textedit-e2e.py."""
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
os.environ.update(QT_QPA_PLATFORMTHEME="kde", PATH=f"{ui.BUILD}/bin:" + os.environ["PATH"])
CTRL = 29
docs = home / "Documents"
docs.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, "-c", "from PIL import Image\nfor n, c in (('Alpha', 'red'), ('Beta', 'green')): Image.new('RGB', (640, 400), c).save(r'%s/' + n + '.png')" % docs], check=True)
ql = subprocess.Popen(["shelf-quicklook", "--service"])


def look(prop):
    out = subprocess.run(["busctl", "--user", f"--address={os.environ['DBUS_SESSION_BUS_ADDRESS']}", "get-property", "org.shelf.QuickLook1",
                          "/QuickLook", "org.shelf.QuickLook1", prop], capture_output=True, text=True).stdout.strip()
    return out.split(" ", 1)[-1].strip('"')


ui.hold_pointer()
for kind in ("open", "save"):
    portal = subprocess.Popen(["bash", str(Path(__file__).with_name("portal-e2e.sh")), ui.BUILD, kind, str(docs)], start_new_session=True,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ, PORTAL_LOG="/dev/null"))
    title = "Export" if kind == "save" else "Open"        # the window that asks has the same app id
    p = ui.window("portal " + title, 25)
    ui.check(f"{kind}: panel", p is not None, p)
    if not p:
        ui.capture(f"panel-{kind}-none-{mode}")
        os.killpg(portal.pid, 15)
        continue
    time.sleep(2)
    if kind == "save":
        ui.type_text("a b")
        ui.check("save: a space in the name stays a space", look("Visible") == "false", look("Visible"))
        if p[3] < 300:      # the small panel: open it up
            ui.capture(f"panel-save-small-{mode}")
    ui.capture(f"panel-{kind}-{mode}")
    ui.click(p[0] + 230, p[1] + (110 if kind == "open" else 172))
    ui.key(57)
    time.sleep(1.5)
    ui.check(f"{kind}: Space shows Quick Look", look("Visible") == "true", look("CurrentUri"))
    ui.capture(f"panel-{kind}-quicklook-{mode}")
    ui.key(57)
    time.sleep(1)
    ui.check(f"{kind}: Space again closes it", look("Visible") == "false")
    ui.check(f"{kind}: the panel is still there", ui.window("portal " + title, 1) is not None, ui.active_window())
    ui.pointer("keydown", CTRL, "key", 21, "keyup", CTRL)
    time.sleep(1.2)
    ui.check(f"{kind}: Cmd+Y too", look("Visible") == "true")
    ui.key(ui.ESC)
    time.sleep(1)
    ui.check(f"{kind}: Esc closes only Quick Look", look("Visible") == "false" and ui.window("portal " + title, 1) is not None)
    ui.key(57)
    time.sleep(1)
    f = ui.window("portal " + title, 1)
    if f:
        ui.click(f[0] + f[2] - 60, f[1] + f[3] - 32)      # Open / Save (Quick Look covers Cancel)
        time.sleep(1)
        ui.check(f"{kind}: closing the panel takes Quick Look along", look("Visible") == "false" and ui.window("portal " + title, 0.5) is None,
                 (look("Visible"), ui.window("portal " + title, 0.5)))
    os.killpg(portal.pid, 15)
    time.sleep(1)
    subprocess.run(["busctl", "--user", f"--address={os.environ['DBUS_SESSION_BUS_ADDRESS']}", "call", "org.shelf.QuickLook1", "/QuickLook", "org.shelf.QuickLook1", "Hide"])
ql.terminate()
ui.finish()
