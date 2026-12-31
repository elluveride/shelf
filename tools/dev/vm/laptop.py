#!/usr/bin/env python3
"""A laptop and a computer with two graphics cards, as far as a virtual machine can play them.

  tools/dev/vm/laptop.py laptop OUT IMAGE        a made-up battery (kernel module test_power) and a lid (uinput): menu bar, warnings, what
                                                 closing the lid does
  tools/dev/vm/laptop.py cards OUT IMAGE CARD2   a second card with a screen (virtio, qxl, std), or "vkms": one that can't draw, as a
                                                 USB dock. Login, both screens, a window moved between them, the second card gone at the next login

IMAGE is one with Shelf's packages (docs/vm-tests.md). Pictures land in OUT, the machine "laptop" is kept. Not shown by this: a real panel
with its brightness, a real battery's chip, the firmware's part in sleeping, real drivers copying pictures between cards."""
import re
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

VM = Path(__file__).resolve().with_name("vm.py")
NAME = "laptop"
failures = []
LID = """import fcntl, os, struct, sys, time
f = os.open("/dev/uinput", os.O_WRONLY)
for request, value in ((0x40045564, 5), (0x4004556d, 0)):   # UI_SET_EVBIT EV_SW, UI_SET_SWBIT SW_LID
    fcntl.ioctl(f, request, value)
fcntl.ioctl(f, 0x405c5503, struct.pack("HHHH80sI", 0x19, 0, 5, 0, b"Lid Switch", 0))
fcntl.ioctl(f, 0x5501)
last = 0
while True:
    now = int(os.path.exists("/run/lid-closed"))
    if now != last:
        os.write(f, struct.pack("llHHi", 0, 0, 5, 0, now) + struct.pack("llHHi", 0, 0, 0, 0, 0))
        last = now
    time.sleep(0.1)
"""


def vm(*args, must=True):
    r = subprocess.run([VM, *map(str, args)], capture_output=True, text=True)
    if must and r.returncode:
        sys.exit((r.stderr or r.stdout).strip())
    return r


def root(cmd):
    return vm("run", NAME, cmd, must=False).stdout.strip()


def user(cmd):
    return vm("run", NAME, "--user", cmd, must=False).stdout.strip()


def until(what, seconds, pause=0.7):
    end = time.time() + seconds
    while not (got := what()) and time.time() < end:
        time.sleep(pause)
    return got


def check(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}{f': {detail}' if detail else ''}", flush=True)
    if not ok:
        failures.append(name)
    return ok


def drawn(path):
    small = Image.open(path).convert("RGB").resize((64, 40))
    return len({(r // 8, g // 8, b // 8) for r, g, b in small.get_flattened_data()}) > 20


def picture(name, *more):
    vm("shot", NAME, OUT / f"{name}.png", *more)
    return OUT / f"{name}.png"


def desktops():
    return len(root("journalctl -b --no-pager -o cat -t shelf-shell | grep '^login: desktop'").splitlines())


def sign_in(count=1):
    if not until(lambda: root("pgrep -f '[s]ddm-greeter'"), 90):
        return False
    time.sleep(5)
    vm("type", NAME, "tester")
    vm("key", NAME, "ret")
    ok = until(lambda: desktops() >= count, 90)
    time.sleep(6)
    return ok


def screens():
    text = re.sub(r"\x1b\[[0-9;]*m", "", user("kscreen-doctor -o"))
    return {m[1]: "enabled" in m[2] for m in re.finditer(r"Output: \d+ (\S+)(.*?)(?=Output: |\Z)", text, re.S)}


def machine(*options):
    vm("stop", NAME, must=False)
    vm("rm", NAME)
    vm("new", NAME, IMAGE)
    vm("start", NAME, "--bios", *options)   # the UEFI firmware of these machines hangs now and then with changed devices


def laptop():
    machine()
    root("echo test_power > /etc/modules-load.d/laptop.conf; echo uinput >> /etc/modules-load.d/laptop.conf; "
         "echo 'options test_power ac_online=off usb_online=off battery_status=discharging battery_capacity=64' > /etc/modprobe.d/laptop.conf; modprobe test_power; modprobe uinput")
    (OUT / "lid.py").write_text(LID)
    vm("put", NAME, OUT / "lid.py", "/root/lid.py")
    root("systemd-run -q --unit=lid python3 /root/lid.py; sleep 2")
    if not check("login", sign_in()):
        return
    print("     " + root("upower -d | grep -E 'native-path|power supply|state|percentage|lid|on-battery'; ls /sys/class/power_supply").replace("\n", "\n     "))
    battery = "/sys/module/test_power/parameters/"
    picture("battery-64")
    check("UPower takes it for a laptop", root("upower -d | grep lid-is-present | grep -c yes") == "1")
    for value in (9, 4):
        root(f"echo {value} > {battery}battery_capacity")
        time.sleep(40)   # UPower looks every 30 s
        picture(f"battery-{value}")
        print(f"     at {value} %: " + root("upower -d | grep -E 'percentage|warning-level' | sort -u | tr -s ' ' | tr '\\n' ','"))
    root(f"echo on > {battery}ac_online; echo charging > {battery}battery_status; echo 80 > {battery}battery_capacity")
    time.sleep(35)
    picture("battery-charging")

    print("     who minds the lid: " + root("systemd-inhibit --list --no-pager --no-legend | grep -i lid | tr -s ' '"))
    # Plasma's power management leaves the lid alone in a virtual machine: here it gets a real laptop's setting. (With a second screen a lid
    # should do nothing. That can't be tried: Plasma goes by the kind of the plug, and every screen in here is "Virtual".)
    user("for g in AC Battery LowBattery; do kwriteconfig6 --file powerdevilrc --group $g --group SuspendAndShutdown --key LidAction 1; done; systemctl --user restart plasma-powerdevil; sleep 5")
    slept = "journalctl -k -b --no-pager -o cat | grep -c 'PM: suspend entry'"
    before = int(root(slept))
    # A virtual machine doesn't come back from a real sleep. The kernel's test mode goes all the way (the lock screen, the programs held
    # still) but for the devices, and wakes after five seconds
    root("echo freezer > /sys/power/pm_test")
    subprocess.run([VM, "run", NAME, "touch /run/lid-closed; (sleep 4; rm -f /run/lid-closed) >/dev/null 2>&1 &"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(20)
    awake = until(lambda: vm("run", NAME, "true", must=False).returncode == 0, 60, 2)
    check("the lid closes: the computer sleeps, and wakes again", bool(awake) and int(root(slept) or 0) > before,
          root("journalctl -k -b --no-pager -o short-monotonic | grep -E 'PM: suspend (entry|exit)' | tail -2 | tr '\\n' ' '"))
    if awake:
        root("rm -f /run/lid-closed")
        time.sleep(4)
        hint = "loginctl show-session $(loginctl show-user tester -p Display --value) -p LockedHint --value"
        check("it is locked after sleeping", root(hint) == "yes")
        check("the lock screen is drawn", drawn(picture("after-sleep")))
        vm("type", NAME, "tester")
        vm("key", NAME, "ret")
        check("the password unlocks it", bool(until(lambda: root(hint) == "no", 15)))
        time.sleep(2)
        check("the desktop is back", drawn(picture("back")))


def cards(second):
    dock = second == "vkms"
    machine(*([] if dock else ["--card2", second]))
    if dock:
        root("echo vkms > /etc/modules-load.d/vkms.conf; systemctl reboot")
        time.sleep(8)
        until(lambda: vm("run", NAME, "true", must=False).returncode == 0, 90)
    print("     " + root("for c in /sys/class/drm/card? /sys/class/drm/renderD*; do echo $(basename $c) $(basename $(readlink $c/device/driver)); done; ls /sys/class/drm").replace("\n", " "))
    if not check("login", sign_in()):
        picture("no-login")
        return
    check("KWin has a graphics card", not root("journalctl -b --no-pager -o cat _COMM=kwin_wayland | grep 'Failed to open drm'"))
    kwin = root("tr '\\0' '\\n' < /proc/$(pgrep -x kwin_wayland)/environ | grep -c KWIN_DISABLE_VULKAN")
    check("KWin keeps Vulkan for the copies between the cards", kwin == "0")
    on = screens()
    check("both screens are on", len(on) == 2 and all(on.values()), str(on))
    check("the first screen is drawn", drawn(picture("first")))
    if not dock:
        check("the second screen is drawn", drawn(picture("second", "--card2")))
    print("     " + user("shelf-gpu-verify").replace("\n", "\n     "))
    vm("key", NAME, "meta_l-spc")
    time.sleep(1)
    vm("type", NAME, "calcul")
    time.sleep(1.5)
    vm("key", NAME, "ret")
    check("an app opens", bool(until(lambda: root("pgrep -x shelf-calculato"), 15)))
    time.sleep(2)
    picture("app-first")
    script = "/tmp/move.js"
    root(f"echo 'const w = workspace.windowList().find(w => String(w.resourceClass).includes(\"calculator\")); const from = w.output; workspace.sendClientToScreen(w, workspace.screens.find(s => s !== from)); print(\"moved from \" + from.name + \" to \" + w.output.name);' > {script}; chmod 644 {script}")
    user(f"n=$(busctl --user call org.kde.KWin /Scripting org.kde.kwin.Scripting loadScript s {script} | cut -d' ' -f2); busctl --user call org.kde.KWin /Scripting/Script$n org.kde.kwin.Script run")
    time.sleep(2)
    moved = root("journalctl -b --no-pager -o cat _COMM=kwin_wayland | grep -o 'moved from .*' | tail -1")
    check("a window goes to the other screen", bool(moved) and moved.split()[2] != moved.split()[4], moved)
    picture("app-moved")
    if not dock:
        picture("app-moved-second", "--card2")
    # the card is gone at the next start: a dock left at home, a card taken out
    root("rm -f /etc/modules-load.d/vkms.conf")
    if dock:
        root("systemctl reboot")
        time.sleep(8)
        until(lambda: vm("run", NAME, "true", must=False).returncode == 0, 90)
    else:
        vm("stop", NAME)
        vm("start", NAME, "--bios")
    check("login without the second card", sign_in())
    check("the desktop is drawn", drawn(picture("one-card")), str(screens()))


if __name__ == "__main__":
    if len(sys.argv) < 4 or sys.argv[1] not in ("laptop", "cards") or len(sys.argv) != (4 if sys.argv[1] == "laptop" else 5):
        sys.exit(__doc__)
    OUT, IMAGE = Path(sys.argv[2]).resolve(), sys.argv[3]
    OUT.mkdir(parents=True, exist_ok=True)
    laptop() if sys.argv[1] == "laptop" else cards(sys.argv[4])
    check("the machine answers", root("echo here") == "here")
    faults = root("journalctl --no-pager -o cat | grep -E 'TypeError|ReferenceError|Unable to assign|dumped core|is not a type' | grep -v guest-exec | sort | uniq -c | head -8")
    check("no errors of Shelf's in the journal", not faults, faults)
    (OUT / "journal.txt").write_text(root("journalctl --no-pager -o short-precise | grep -v qemu-ga"))
    print("RESULT " + ("ok" if not failures else f"{len(failures)} failed: " + "; ".join(failures)))
    sys.exit(bool(failures))
