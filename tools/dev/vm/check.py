#!/usr/bin/env python3
"""Does Shelf work in a fresh virtual machine? Starts one, signs in on the login screen, uses the desktop, locks, signs out and in again.

  tools/dev/vm/check.py OUT IMAGE [options of "vm.py start": --card qxl --res 1024x768 --mem 3072 --cpus 2 --bios ...]

IMAGE is one with Shelf's packages (docs/vm-tests.md). Pictures and journal.txt land in OUT. Ends with RESULT ok or the failures. The
machine "check" is kept for a look: vm.py stop check. The account is tester/tester, new in every run."""
import re
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

VM = Path(__file__).with_name("vm.py")
if len(sys.argv) < 3:
    sys.exit(__doc__)
OUT, IMAGE, OPTIONS = Path(sys.argv[1]).resolve(), sys.argv[2], sys.argv[3:]
OUT.mkdir(parents=True, exist_ok=True)
NAME = "check"
failures = []


def vm(*args, must=True):
    r = subprocess.run([VM, *map(str, args)], capture_output=True, text=True)
    if must and r.returncode:
        sys.exit((r.stderr or r.stdout).strip())
    return r


def root(cmd):
    return vm("run", NAME, cmd, must=False).stdout.strip()


def user(cmd):
    return vm("run", NAME, "--user", cmd, must=False).stdout.strip()


def until(what, seconds):
    end = time.time() + seconds
    while not (got := what()) and time.time() < end:
        time.sleep(0.7)
    return got


def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{f': {detail}' if detail else ''}", flush=True)
    if not ok:
        failures.append(name)
    return ok


def picture(name):
    path = OUT / f"{name}.png"
    vm("shot", NAME, path)
    return path


def drawn(path):   # not one colour, and not a boot console's few letters
    small = Image.open(path).convert("RGB").resize((64, 40))
    return len({(r // 8, g // 8, b // 8) for r, g, b in small.get_flattened_data()}) > 20


def journal(what, since=""):
    return root(f"journalctl -b --no-pager -o cat _COMM=shelf-shell + _COMM=kwin_wayland + _COMM=startshelf {since} | grep -E '{what}'")


def greeter():
    if not until(lambda: root("pgrep -f '[s]ddm-greeter'"), 60):
        return False
    time.sleep(4)
    return True


def sign_in(label, count):
    """`count`: how many desktops this start of the machine has seen, this one included"""
    vm("type", NAME, "tester")
    vm("key", NAME, "ret")
    lines = until(lambda: (n := journal("^login: desktop").splitlines()) and len(n) >= count and n, 90) or []
    session = root("journalctl -b --no-pager -o cat -t sddm | grep 'selected, command' | tail -1")
    check(f"{label}: the login screen starts Shelf", "/startshelf" in session, "" if "/startshelf" in session else session)
    check(f"{label}: the shell has drawn the desktop", len(lines) >= count, lines[-1][7:] if lines else "nothing in 90 s")
    time.sleep(5)
    path = picture(label.replace(" ", "-"))
    check(f"{label}: it is on the screen", drawn(path), str(path))
    lost = journal("Failed to open drm")
    check(f"{label}: KWin has the graphics card", not lost, lost)
    return len(lines) >= count


vm("stop", NAME, must=False)
vm("rm", NAME)
vm("new", NAME, IMAGE)
vm("start", NAME, *OPTIONS)
print("     " + root("systemd-detect-virt; ls /sys/class/drm | tr '\\n' ' '; nproc; free -m | awk '/Mem/ {print $2 \" MB\"}'").replace("\n", ", "))
if check("the login screen is up", greeter()):
    check("the login screen is drawn", drawn(picture("login")))
    desktop = sign_in("first login", 1)
else:
    desktop = False
if desktop:   # without one the rest would only fail one after the other
    fx = user("busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects loadedEffects")
    check("KWin loads Shelf's effects", "shelf-glass" in fx and "org.shelf.missioncontrol" in fx, fx)
    deco = user("busctl --user call org.kde.KWin /KWin org.kde.KWin supportInformation | grep -o 'Plugin: org[a-z.]*'")
    check("Shelf's title bars", deco == "Plugin: org.shelf.decoration", deco)
    print("     " + user("busctl --user call org.kde.KWin /KWin org.kde.KWin supportInformation | grep -oE 'OpenGL renderer string: [^\\\\]*'"))

    # install.sh turns Shelf's layout for PC keyboards on: Alt is Cmd there, and the Windows key Option
    cmd, option = ("alt", "meta_l") if root("systemctl is-active keyd") == "active" else ("meta_l", "alt")
    root("journalctl --sync")
    vm("key", NAME, f"{option}-spc")
    time.sleep(2)
    krunner = root("journalctl -b --no-pager -o cat -t systemd | grep 'KRunner skipped'")
    check("Opt+Space doesn't call KRunner", not krunner, krunner)
    vm("key", NAME, "esc")

    vm("key", NAME, f"{cmd}-spc")
    time.sleep(1)
    vm("type", NAME, "calcul")
    time.sleep(1.5)
    picture("spotlight")
    vm("key", NAME, "ret")
    check("Spotlight opens an app", bool(until(lambda: root("pgrep -x shelf-calculato"), 15)))
    time.sleep(2)
    picture("app")

    folders = user("ls ~")
    check("the home folder has Documents and Downloads", "Documents" in folders and "Downloads" in folders, folders.replace("\n", " "))
    sound = user("wpctl status | sed -n '/Sinks:/,/Sources:/p' | grep -c vol")
    check("there is a sound output", sound not in ("", "0"))

    hint = "loginctl show-session $(loginctl show-user tester -p Display --value) -p LockedHint --value"
    root("loginctl lock-sessions")
    check("it locks", bool(until(lambda: root(hint) == "yes", 15)))
    time.sleep(3)
    check("the lock screen is drawn", drawn(picture("lock")))
    vm("type", NAME, "tester")
    vm("key", NAME, "ret")
    check("the password unlocks it", bool(until(lambda: root(hint) == "no", 15)))
    time.sleep(1.5)
    check("the desktop is back", drawn(picture("unlocked")))

    vm("key", NAME, f"{cmd}-shift-q")
    time.sleep(2)
    picture("log-out")
    vm("key", NAME, "ret")
    check("it logs out", bool(until(lambda: not root("pgrep -x shelf-shell"), 30)))
    if check("the login screen comes back", greeter()):
        sign_in("second login", 2)

    root("systemctl reboot")
    time.sleep(8)
    if check("it restarts to the login screen", bool(until(lambda: root("pgrep -f '[s]ddm-greeter'"), 120))):
        time.sleep(4)
        sign_in("after a restart", 1)

faults = root("journalctl --no-pager -o cat | grep -E 'TypeError|ReferenceError|Unable to assign|Unregistered output type|dumped core|Out of memory|is not a type' | grep -v guest-exec | sort | uniq -c | head -8")
check("no errors of Shelf's in the journal", not faults, faults)
units = user("systemctl --user --failed --plain --no-legend --no-pager; systemctl --failed --plain --no-legend --no-pager")
check("no failed services", not units, units)
(OUT / "journal.txt").write_text(root("journalctl --no-pager -o short-precise | grep -v 'qemu-ga'"))
print("RESULT " + ("ok" if not failures else f"{len(failures)} failed: " + "; ".join(failures)))
sys.exit(bool(failures))
