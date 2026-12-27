#!/usr/bin/env python3
"""The computer's own banners in the nested KWin: disk almost full (a file stands in for the disk), low battery (mock UPower on a
private bus), Background Items Added, and the click to Settings:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=/tmp/shots SHELF_DEV_DISK=/tmp/shots/disk
  SHOT_APP_CMD='python3 tools/dev/system-notices.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 \\
      tools/dev/netmock/shots.sh build OUT dark-run-notices          (write "500000000000 30000000000" to the disk file first: close enough to look every minute)
UPower is asked once at the start and again when it appears, so the mock can start here."""
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
CONFIG = Path(os.environ["XDG_CONFIG_HOME"])
assert "/.config" not in str(CONFIG), CONFIG
W = int(ui.kwin_js("print(workspace.activeScreen.geometry.width)"))


def banners():
    return int(ui.kwin_js('let h = 0; for (const w of workspace.windowList()) if (!w.deleted && !w.hidden && w.resourceClass.includes("shelf") '
                          '&& w.frameGeometry.width < 400 && w.frameGeometry.x > 900 && w.frameGeometry.y < 60 && w.layer >= 8) h = Math.round(w.frameGeometry.height); print(h)'))


def dismiss():
    ui.pointer("drag", W - 200, 75, W - 30, 75, 20)
    time.sleep(0.8)
    ui.move(300, 500)


ui.hold_pointer()
ui.move(300, 500)
ui.check("nothing at the start", banners() == 0, banners())
known = Path(os.environ["XDG_STATE_HOME"]) / "shelf/background-items.json"
ui.check("what is there is taken as known", ui.wait_for(known.exists, 5))

auto = CONFIG / "autostart"
for name in ("Zoom", "Dropbox", "Slack"):
    (auto / f"{name.lower()}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName={name}\nExec=true\n")
ui.check("background items: a banner", ui.wait_for(lambda: banners() > 0, 6))
time.sleep(0.8)
ui.capture(f"notice-background-{MODE}")
ui.click(W - 200, 75, 1.0)
g = ui.window("org.shelf.settings", 12)
ui.check("a click opens Settings", g is not None, g)
time.sleep(2)
ui.capture(f"notice-login-items-{MODE}")
ui.quit_apps("shelf-settings")
time.sleep(1)

upower = subprocess.Popen([sys.executable, f"{ui.HERE}/netmock/mock-upower.py", "--percent", "9"])
ui.check("low battery: a banner", ui.wait_for(lambda: banners() > 0, 8))
time.sleep(6.5)
ui.check("it stays", banners() > 0)
ui.capture(f"notice-battery-{MODE}")
subprocess.run(["gdbus", "call", "--address", os.environ["DBUS_SYSTEM_BUS_ADDRESS"], "--dest", "org.freedesktop.UPower", "--object-path", "/org/shelf/NetMock",
                "--method", "org.shelf.NetMock.Charge", "9.0", "uint32 1"], check=True, stdout=subprocess.DEVNULL)
ui.check("plugged in: it goes", ui.wait_for(lambda: banners() == 0, 5))
upower.terminate()

Path(os.environ["SHELF_DEV_DISK"]).write_text("500000000000 9000000000")
ui.check("disk almost full: a banner", ui.wait_for(lambda: banners() > 0, 75))
time.sleep(0.8)
ui.move(W - 200, 75, 0.8)
ui.capture(f"notice-disk-{MODE}")
ui.move(300, 500)
dismiss()
ui.check("dismissed", banners() == 0)
time.sleep(62)
ui.check("not said again a minute later", banners() == 0)
ui.finish()
