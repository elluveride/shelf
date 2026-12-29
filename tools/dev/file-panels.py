#!/usr/bin/env python3
"""The QML apps' file panels are Shelf's own (the portal's), not Qt's bare dialog: a picture for the account in Settings and in the Setup
Assistant, and a VPN file. Accounts and network are stand-ins on a private system bus.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  NETMOCK_VPN=1 SHOT_APP_EXITS=1 SHOT_APP_WAIT=240 SHOT_APP_CMD="python3 $PWD/tools/dev/file-panels.py light" \\
    tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build <out> light-run-panels"""
import atexit
import base64
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
ADDR, TMP = os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"], os.environ["NETMOCK_TMP"]
assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] == ADDR and "/run/dbus/" not in ADDR
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", PLASMA_INTEGRATION_USE_PORTAL="1", QT_FORCE_STDERR_LOGGING="1")


def start(*cmd, log):
    p = subprocess.Popen(list(map(str, cmd)), stdout=open(f"{ui.OUT}/{log}-{MODE}.log", "w"), stderr=subprocess.STDOUT, start_new_session=True)
    atexit.register(lambda: p.poll() is None and os.killpg(p.pid, 15))
    return p


def press(app, window, name):
    b, g = a11y.find(app, name), ui.window(window, 5)
    ui.check(f"{name!r} is there", b and g, (b, g))
    if b and g:
        ui.click(g[0] + b[0] + b[2] / 2, g[1] + b[1] + b[3] / 2, 1)


def panel(title, shot, nth=0):
    """the panel called `title`: whose it is; then its nth file is chosen"""
    g = ui.window(title, 10)
    ui.check(f"{shot}: a panel opens", g is not None)
    time.sleep(1.5)
    ui.capture(f"panel-{shot}-{MODE}")
    if not g:
        return
    pid = ui.kwin_js("for (const w of workspace.windowList()) if (w.caption.includes(%r)) print(w.pid)" % title).splitlines()[-1]
    who = os.path.basename(os.readlink(f"/proc/{pid}/exe"))
    ui.check(f"{shot}: it is Shelf's, not Qt's", who == "xdg-desktop-portal-shelf", who)
    ui.click(g[0] + 230 + 116 * nth, g[1] + 110)
    ui.click(g[0] + g[2] - 60, g[1] + g[3] - 32, 2)
    ui.check(f"{shot}: Open closes it", ui.window(title, 0) is None)


# the panel opens in the home folder, and its filter leaves one file to choose each time
from PIL import Image  # noqa: E402

Image.radial_gradient("L").convert("RGB").resize((300, 300)).save(home / "me.png")
key = lambda: base64.b64encode(os.urandom(32)).decode()  # noqa: E731
(home / "office.conf").write_text(f"[Interface]\nPrivateKey = {key()}\nAddress = 10.9.0.2/32\n\n[Peer]\nPublicKey = {key()}\nAllowedIPs = 10.9.0.0/24\nEndpoint = 192.0.2.1:51820\n")

start(sys.executable, HERE / "netmock/mock-accounts.py", "--ready", f"{TMP}/a.ready", "--homes", f"{TMP}/homes", log="mock-accounts")
start(sys.executable, HERE / "netmock/mock-nm.py", "--ready", f"{TMP}/n.ready", log="mock-nm")
start("bash", HERE / "portal-e2e.sh", ui.BUILD, "none", log="portal")
ui.check("the stand-ins run", ui.wait_for(lambda: os.path.exists(f"{TMP}/a.ready") and os.path.exists(f"{TMP}/n.ready"), 15))
VERSION = ["gdbus", "call", "--session", "--dest", "org.freedesktop.portal.Desktop", "--object-path", "/org/freedesktop/portal/desktop",
           "--method", "org.freedesktop.DBus.Properties.Get", "org.freedesktop.portal.FileChooser", "version"]
ui.check("the portal is up", ui.wait_for(lambda: subprocess.run(VERSION, capture_output=True).returncode == 0, 30))   # apps look once, at their start
ui.hold_pointer()

app = start(f"{ui.BUILD}/bin/shelf-settings", "--pane", "users", log="settings-users")
ui.window("org.shelf.settings", 20)
time.sleep(2.5)
own = [t[2] for t in a11y.controls("shelf-settings") if t[2].startswith("Info about ")]
press("shelf-settings", "org.shelf.settings", own[0] if own else "Info about")
press("shelf-settings", "org.shelf.settings", "Choose File\u2026")
panel("Choose a Picture", "users")
ui.capture(f"users-chosen-{MODE}")
press("shelf-settings", "org.shelf.settings", "Done")
ui.check("users: the picture is the account's", ui.wait_for(lambda: ui.mock_calls("SetIconFile", "org.freedesktop.Accounts"), 5))
app.terminate()
app.wait()

app = start(f"{ui.BUILD}/bin/shelf-settings", "--pane", "network/vpn", log="settings-vpn")
ui.window("org.shelf.settings", 20)
time.sleep(2.5)
press("shelf-settings", "org.shelf.settings", "Import Configuration\u2026")
panel("Import a VPN configuration", "vpn", 1)       # after the picture, which is greyed out
ui.check("vpn: imported", ui.wait_for(lambda: any("office" in t[2] for t in a11y.walk(a11y.app("shelf-settings"))), 8))
ui.capture(f"vpn-chosen-{MODE}")
app.terminate()
app.wait()

app = start(f"{ui.BUILD}/bin/shelf-setup-assistant", "--page", "picture", log="setup")
ui.window("org.shelf.setupassistant", 20)
time.sleep(2.5)
press("shelf-setup-assistant", "org.shelf.setupassistant", "Choose File\u2026")
panel("Choose a Picture", "setup")
ui.check("setup: the picture is saved", ui.wait_for(lambda: (home / ".face.icon").exists(), 5))
ui.capture(f"setup-chosen-{MODE}")
app.terminate()
app.wait()
text = "".join(Path(f"{ui.OUT}/{n}-{MODE}.log").read_text(errors="replace") for n in ("settings-users", "settings-vpn", "setup"))
ui.check("no QML errors", not any(w in text for w in ("TypeError", "ReferenceError", "Unable to assign", "is not a type")), text[-600:])
ui.finish()
