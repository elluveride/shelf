#!/usr/bin/env python3
"""Runs inside tools/dev/users-e2e.sh: adds, changes and deletes accounts by pointer and keyboard, answers Shelf's own password
dialog (cancel, wrong, right), then switches users from the Apple menu. Every account is mock-accounts.py's."""
import atexit
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import uidrive as ui  # noqa: E402

MODE = sys.argv[1]
ADDR, TMP = os.environ["NETMOCK_PRIVATE_SYSTEM_BUS"], os.environ["NETMOCK_TMP"]
assert os.environ["DBUS_SYSTEM_BUS_ADDRESS"] == ADDR and "/run/dbus/" not in ADDR
assert "sam:" in Path("/etc/passwd").read_text() and os.stat("/run/polkit").st_uid == os.getuid(), "only in users-e2e.sh's sandbox"
import a11y  # noqa: E402

ACCOUNTS, APP = "org.freedesktop.Accounts", "shelf-settings"
RIGHT, NEW = "right1", "newpass22"


def start(*cmd, log):
    p = subprocess.Popen(cmd, stdout=open(f"{ui.OUT}/{log}-{MODE}.log", "w"), stderr=subprocess.STDOUT)
    atexit.register(p.kill)
    return p


def mock(member, *args, service=ACCOUNTS):
    out = subprocess.run(["busctl", f"--address={ADDR}", "--json=short", "call", service, "/org/shelf/NetMock", "org.shelf.NetMock", member,
                          *(["s" * len(args), *args] if args else [])], check=True, capture_output=True, text=True).stdout
    return json.loads(out)["data"] if out.strip() else []


def calls(member):
    return ui.mock_calls(member, ACCOUNTS)


def shot(name):
    ui.capture(f"users-{name}-{MODE}")


def until(test, limit=10):
    end = time.time() + limit
    while time.time() < end:
        r = test()
        if r:
            return r
        time.sleep(0.2)
    return test()


def press(name, role=None, app=APP, window="org.shelf.settings", settle=0.8):
    b, g = a11y.find(app, name, role), ui.window(window, 5)
    if not b or not g:
        shot("missing")
        ui.check(f"{name!r} is there", False, (b, g))
        return False
    ui.click(g[0] + b[0] + b[2] / 2, g[1] + b[1] + b[3] / 2, settle)
    return True


def gone(name):
    return until(lambda: not a11y.find(APP, name, wait=0), 6)


def says(text):
    return any(text in t[2] for t in a11y.walk(a11y.app(APP)))


def dialog(up=True):
    return until(lambda: bool(ui.window("org.shelf.polkitagent", 0)) == up, 10)


def fill(name):
    ui.type_text(name)
    for _ in range(2):
        ui.key(ui.TAB)
    for _ in range(2):
        ui.type_text(NEW)
        ui.key(ui.TAB)


for _ in range(60):   # KWin may lock a fresh session by itself; the stand-in opens it again
    time.sleep(0.5)
    if "false" in subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.ScreenSaver", "--object-path", "/ScreenSaver",
                                  "--method", "org.freedesktop.ScreenSaver.GetActive"], capture_output=True, text=True).stdout:
        break
start(sys.executable, f"{ui.HERE}/netmock/mock-accounts.py", "--ready", f"{TMP}/a.ready", "--homes", f"{TMP}/homes", log="mock-accounts")
start(sys.executable, f"{ui.HERE}/netmock/mock-polkit.py", "--run-dir", "/run/polkit", "--ready", f"{TMP}/p.ready", log="mock-polkit")
ui.check("the stand-ins run", until(lambda: os.path.exists(f"{TMP}/a.ready") and os.path.exists(f"{TMP}/p.ready")))
start(f"{ui.BUILD}/bin/shelf-polkit-agent", "--process", str(os.getpid()), log="agent")
mock("Set", "mode", "ask")
time.sleep(3)
ui.hold_pointer()
start(f"{ui.BUILD}/bin/shelf-settings", "--pane", "users", log="settings")
ui.check("Settings opens", ui.window("org.shelf.settings", 20))
time.sleep(2)
shot("pane")

way = []
for _ in range(12):
    ui.key(ui.TAB, 0.2)
    f = a11y.focused(APP)
    way.append(f[2] if f else "")
ui.check("Tab reaches the accounts and Add User", "Info about Sam Lee" in way and "Add User\u2026" in way, way)

# ---- add: cancelled, a wrong password, then the right one
press("Add User\u2026")
fill("Zoe Day")
time.sleep(0.5)
shot("add")
press("Create User")
ui.check("Shelf's password dialog asks", dialog())
time.sleep(1)
shot("add-password")
ui.key(ui.ESC)
dialog(False)
ui.check("cancelled: said so, sheet still open", until(lambda: says("Nothing was changed")))
shot("add-cancelled")
ui.type_text(NEW)   # the password was wiped, the field has the keyboard
ui.key(ui.TAB)
ui.type_text(NEW)
ui.key(ui.RETURN)
ui.check("Return in the password field is Create User", dialog())
time.sleep(0.8)
ui.type_text("wrong")
ui.key(ui.RETURN, 1.5)
ui.check("a wrong password asks again", ui.window("org.shelf.polkitagent", 1))
shot("add-wrong")
ui.type_text(RIGHT)
ui.key(ui.RETURN, 1.5)
time.sleep(1)
if ui.window("org.shelf.polkitagent", 1):   # SetPassword asks a second time: the mock keeps no authorisation
    ui.type_text(RIGHT)
    ui.key(ui.RETURN, 1.5)
ui.check("the sheet closes", gone("Create User"))
ui.check("the new account is listed", until(lambda: a11y.find(APP, "Info about Zoe Day", wait=0)))
made = [c["body"] for c in calls("CreateUser")]
ui.check("standard account asked for", made and made[-1][1:] == ["Zoe Day", 0], made)
ui.check("only the hash was sent", calls("SetPassword") and all(c["body"][0].startswith("$y$") and c["body"][1] == "" for c in calls("SetPassword")))
shot("added")

# ---- your own account: nothing dangerous can be clicked
own = [t[2] for t in a11y.controls(APP) if t[2].startswith("Info about ")][0]
press(own)
shot("own")
before = len(calls("DeleteUser")) + len(calls("SetAccountType"))
g = ui.window("org.shelf.settings")
for x, y in ((857 - 350, 631 - 79), (892 - 350, 563 - 79)):   # Delete User… and the switch: dimmed, so no control for a screen reader
    ui.click(g[0] + x, g[1] + y)
ui.check("both are dimmed", not a11y.find(APP, "Delete this account*", "push button", wait=0) and not a11y.find(APP, "Allow this user*", "push button", wait=0))
ui.check("own account: neither deleted nor demoted", len(calls("DeleteUser")) + len(calls("SetAccountType")) == before and not ui.window("org.shelf.polkitagent", 0))
ui.key(ui.ESC, 0.8)

# ---- somebody else: account type, then delete
press("Info about Sam Lee")
shot("other")
press("Allow this user to administer this computer*")
ui.check("changing the type asks", dialog())
time.sleep(0.8)
ui.type_text(RIGHT)
ui.key(ui.RETURN, 1.5)
ui.check("the type is changed", until(lambda: [c["body"] for c in calls("SetAccountType")] == [[1]]))
press("Delete this account, Delete User\u2026")
time.sleep(0.5)
shot("delete")
ui.key(ui.RETURN, 0.8)
ui.check("Return doesn't delete", not calls("DeleteUser") and not ui.window("org.shelf.polkitagent", 0))
if not a11y.find(APP, "Delete User", wait=1):
    press("Info about Sam Lee")
    press("Delete this account, Delete User\u2026")
press("Delete User")
ui.check("deleting asks", dialog())
time.sleep(0.8)
ui.type_text(RIGHT)
ui.key(ui.RETURN, 1.5)
ui.check("deleted, home folder kept", until(lambda: [c["body"][1] for c in calls("DeleteUser")] == [False]), [c["body"] for c in calls("DeleteUser")])
ui.check("no longer listed", gone("Info about Sam Lee"))
ui.check("what the PAM stand-in saw", True, mock("Tries", service="org.freedesktop.PolicyKit1"))
logs = "".join(p.read_text(errors="replace") for p in Path(ui.OUT).glob(f"*-{MODE}.log"))
ui.check("no password in any log", NEW not in logs and RIGHT not in logs)

# ---- Switch User: in the menu bar, Control Center, Spotlight and the Apple menu
ui.quit_apps("shelf-settings")
time.sleep(1)
press_bar = a11y.find("shelf-shell", "Switch User")
ui.check("the menu bar has the user item", press_bar)
if press_bar:
    ui.click(press_bar[0] + press_bar[2] / 2, 14, 1)
    shot("bar-menu")
    ui.key(ui.ESC, 0.6)
ui.shell("ToggleControlCenter")
time.sleep(1.5)
shot("control-center")
ui.shell("CloseAll")
time.sleep(0.8)
for query in ("switch user", "define run", "swam"):
    ui.shell("ShowSpotlight", query)
    time.sleep(1.8)
    shot("spotlight-" + query.replace(" ", "-"))
    ui.shell("CloseAll")
    time.sleep(0.8)
ui.shell("OpenMenu", "apple")
time.sleep(1.2)
shot("apple-menu")
b = a11y.find("shelf-shell", "Switch User\u2026")
ui.check("Switch User is in the Apple menu", b)
if b:
    ui.shell("OpenMenu", "apple")
    time.sleep(1)
    if not a11y.find("shelf-shell", "Switch User\u2026", wait=1):
        ui.shell("OpenMenu", "apple")
        time.sleep(1)
    ui.key(103)    # Up: the last item, Log Out
    ui.key(103)    # Switch User
    ui.key(ui.RETURN, 0)
    ui.check("SDDM is asked for a login window", until(lambda: len(calls("SwitchToGreeter")) == 1, 12), len(calls("SwitchToGreeter")))
    ui.check("the session is locked", "true" in subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.ScreenSaver", "--object-path",
             "/ScreenSaver", "--method", "org.freedesktop.ScreenSaver.GetActive"], capture_output=True, text=True).stdout)
ui.finish()
