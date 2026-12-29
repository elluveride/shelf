#!/usr/bin/env python3
"""Apps from Arch's repositories in the App Store, with real clicks in the nested KWin; PackageKit is tools/dev/packagekit/daemon.py.
Run it in a sandbox whose /var/cache is empty and with a private system bus:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> SHELF_APPSTORE_ARCH=<archlinux-appstream-data>/usr/share/swcatalog
  SHOT_APP_CMD='python3 tools/dev/appstore-arch.py dark' SHOT_APP_WAIT=120 SHOT_APP_EXITS=1 bwrap --dev-bind / / --tmpfs /dev/dri --tmpfs /var/cache \\
      tools/dev/netmock/private-system-bus.sh tools/dev/kwin-shot.sh build OUT dark-run-arch"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
HERE = os.path.dirname(os.path.abspath(__file__))
assert os.environ.get("NETMOCK_PRIVATE_SYSTEM_BUS") == os.environ.get("DBUS_SYSTEM_BUS_ADDRESS"), "a private system bus only"
D = os.environ["HOME"] + "/pk"
os.makedirs(D, exist_ok=True)
os.environ["PKFAKE"] = D
open(D + "/installed", "w").write("kwin 6.8.4-1\nqt6-base 6.12.1-1\nlinux 7.3.7-1\nfoot 1-1\n")
with open(D + "/pacman", "w") as f:
    f.write(f"#!/bin/sh\ncase \"$*\" in -Q) cat {D}/installed ;; *--print*) printf 'kitty\\nkitty-terminfo\\n' ;; esac\n")
os.chmod(D + "/pacman", 0o755)
os.environ["SHELF_APPSTORE_PACMAN"] = D + "/pacman"
daemon = subprocess.Popen(["python3", HERE + "/packagekit/daemon.py"])
time.sleep(1.5)
app = None


def log():
    return open(D + "/log").read().split("\n")[:-1] if os.path.exists(D + "/log") else []


def show(page):
    global app
    if app:
        app.terminate()
        app.wait(5)
    app = subprocess.Popen([ui.BUILD + "/bin/shelf-appstore", "--standalone", "--offline", "--" + MODE, "--page", page])
    assert ui.window("org.shelf.appstore", 20), "no window"
    time.sleep(4)


def button(name):
    for _, _, n, _, b in a11y.walk(a11y.app("ppstore", 2) or a11y.app("App Store", 2)):
        if n == name and b[2] > 0:
            return b
    return None


def press(name, settle=0.6):
    ui.wait_for(lambda: button(name), 6)
    b, g = button(name), ui.window("org.shelf.appstore", 1)
    ui.check(f"there is {name!r}", b is not None)
    if b:
        ui.click(g[0] + b[0] + b[2] / 2, g[1] + b[1] + b[3] / 2, settle)


ui.hold_pointer()
show("search:terminal")
ui.capture(f"arch-{MODE}-search")
show("app:kitty")
ui.capture(f"arch-{MODE}-product")
press("Get", 2)
ui.capture(f"arch-{MODE}-question")
press("Cancel", 1)
ui.check("Cancel: nothing was asked of PackageKit", log() == [], log())
press("Get", 2)
ui.key(ui.RETURN, 1.5)
ui.capture(f"arch-{MODE}-progress")
ui.check("Return goes on", log() == ["update ['kitty;0;any;extra']"], log())
ui.check("then it can be opened", ui.wait_for(lambda: button("Open"), 10))
press("Uninstall", 1.5)
ui.capture(f"arch-{MODE}-uninstall")
ui.key(ui.RETURN, 1)
ui.check("Return doesn't remove anything", len(log()) == 1, log())
ui.key(1, 1)                       # Esc
ui.check("Esc neither", len(log()) == 1 and button("Open") is not None, log())
os.remove(D + "/done")
show("updates")
time.sleep(2)
ui.capture(f"arch-{MODE}-updates")
press("Update All", 2)
ui.capture(f"arch-{MODE}-updateall")
press("Update", 6)
ui.check("the system was updated", len(log()) == 2 and log()[1].startswith("update ['linux;0"), log())
ui.capture(f"arch-{MODE}-uptodate")
app.terminate()
daemon.kill()
ui.finish()
