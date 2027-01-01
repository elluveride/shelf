#!/usr/bin/env python3
"""The USB image to try Shelf without installing it: builds it in a virtual machine, and starts it from a virtual stick (docs/live-usb.md).

  tools/dev/vm/live.py build PKGS OUT          OUT/shelf-live.iso from packages without Apple's files (free-packages.sh). 15 to 40 minutes
  tools/dev/vm/live.py check OUT ISO [options of "vm.py start": --bios --card qxl --mem 4096 ...] [--basic]
                                               starts it beside somebody's disk and uses it, 4 minutes; with --long 13 more for the clock
  tools/dev/vm/live.py disk                    only makes that disk (image "live-disk"); check does it by itself

The disk has what a system could trip over: a swap partition, an ext4 that wasn't unmounted, half a RAID, a root partition by its type.
After the machine is off it has to be the same, bit by bit. --basic takes the second line of the boot menu. Pictures land in OUT.
Ends with RESULT ok or the failures; the machine "live" is kept for a look."""
import os
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
os.environ["SHELF_VM_USER"] = "guest"
sys.path.insert(0, str(HERE))
import vm as rig  # noqa: E402

VM = HERE / "vm.py"
NAME = "live"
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


def build(pkgs, out):
    out = Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    files = [p for p in sorted(Path(pkgs).glob("*.pkg.tar.zst")) if "-debug-" not in p.name]
    # the usual packages have Apple's pictures in them and must not get into an image for somebody else
    subprocess.run([HERE.parents[1] / "check-free-packages.py", pkgs], check=True)
    name = "make-live"
    vm("rm", name)
    vm("new", name)
    vm("start", name)
    vm("run", name, "mkdir -p /root/pkgs")
    vm("put", name, *files, "/root/pkgs/")
    vm("put", name, HERE / "live-image.sh", "/root/live-image.sh")
    r = vm("run", name, "bash /root/live-image.sh > /root/build.log 2>&1; echo LIVE_RC $?; tail -5 /root/build.log", must=False)
    vm("get", name, "/root/build.log", out / "build.log", must=False)
    print(r.stdout)
    if "LIVE_RC 0" not in r.stdout:
        sys.exit(f"the image couldn't be made: {out}/build.log; the machine {name} is still there")
    for f in ("shelf-live.iso", "shelf-live.iso.sha256"):
        vm("get", name, f"/root/out/{f}", out / f)
    vm("get", name, "/root/work/iso/arch/pkglist.x86_64.txt", out / "packages.txt", must=False)
    subprocess.run(["sha256sum", "-c", "shelf-live.iso.sha256"], cwd=out, check=True)
    page = (HERE.parents[2] / "docs/live-usb.md").read_text().split("## Making the image")[0]
    (out / "README.md").write_text(page.rstrip() + "\n")
    vm("stop", name)
    vm("rm", name)


def disk():
    if (rig.IMAGES / "live-disk.qcow2").exists():
        return
    name = "make-disk"
    vm("rm", name)
    vm("new", name)
    vm("start", name, "--second")
    script = r"""set -e
pacman -Sy --noconfirm --needed mdadm gptfdisk dosfstools e2fsprogs btrfs-progs >/dev/null 2>&1
sgdisk -n1:0:+300M -t1:ef00 -n2:0:+1G -t2:8200 -n3:0:+2G -t3:8304 -n4:0:+1G -t4:8302 -n5:0:+500M -t5:fd00 -n6:0:+500M -t6:fd00 /dev/vdb
partx -u /dev/vdb; udevadm settle
mkfs.vfat -n SOMEBODY /dev/vdb1; mkswap -L theirswap /dev/vdb2; mkfs.ext4 -qL theirroot /dev/vdb3; mkfs.btrfs -qL theirhome /dev/vdb4
mdadm --create /dev/md0 --run --level=1 --raid-devices=2 --metadata=1.2 /dev/vdb5 /dev/vdb6 </dev/null; mkfs.ext4 -qL theirraid /dev/md0; mdadm --stop /dev/md0
mount /dev/vdb3 /mnt; echo thesis > /mnt/thesis.txt; sync; echo more >> /mnt/thesis.txt; sync
dd if=/dev/vdb3 of=/root/dirty bs=4M status=none; umount /mnt; dd if=/root/dirty of=/dev/vdb3 bs=4M conv=fsync status=none
dumpe2fs -h /dev/vdb3 2>/dev/null | grep needs_recovery >/dev/null; sync; echo DISK_OK"""
    out = vm("run", name, script, must=False)
    if "DISK_OK" not in out.stdout:
        sys.exit("the disk couldn't be made: " + out.stdout + out.stderr)
    vm("freeze", name, "live-disk", "--second")


def try_it(out, iso, options):
    out = Path(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    basic, long = "--basic" in options, "--long" in options
    options = [o for o in options if o not in ("--basic", "--long")]
    bios = "--bios" in options

    def picture(name):
        vm("shot", NAME, out / f"{name}.png")
        return out / f"{name}.png"

    def drawn(path):
        small = Image.open(path).convert("RGB").resize((64, 40))
        return len({(r // 8, g // 8, b // 8) for r, g, b in small.get_flattened_data()}) > 20

    def journal(what):
        return root(f"journalctl -b --no-pager -o cat -t shelf-shell -t startshelf -t kwin_wayland | grep -E '{what}'")

    disk()
    vm("rm", NAME)
    vm("new", NAME, "live-disk")
    machine = rig.folder(NAME)
    (machine / "vars.fd").write_bytes((rig.ROOT / "share/edk2/x64/OVMF_VARS.4m.fd").read_bytes())   # not the one of the machine that made the disk
    began = time.time()
    rig.start(NAME, wait=0, usb=str(Path(iso).resolve()), windows_clock=True, **parse(options))
    time.sleep(6 if bios else 9)
    picture("menu")
    vm("key", NAME, *(["down", "ret"] if basic else ["ret"]))
    try:
        rig.wait_agent(NAME, 240)
    except rig.Error as e:
        picture("stuck")
        sys.exit(f"FAIL it starts: {e}")
    lines = until(lambda: journal("^login: desktop"), 150, 2)
    seconds = time.time() - began
    time.sleep(8)
    check("it starts into Shelf by itself", bool(lines), f"{seconds:.0f} s after switching on; {lines}")
    check("it is on the screen", drawn(picture("desktop")))
    print("     " + root("lsblk -no NAME,TRAN,SIZE,RO,MOUNTPOINTS | head -20; cat /proc/cmdline; free -m | sed -n 2p; ls /dev/dri").replace("\n", "\n     "))
    print("     " + user("shelf-gpu-verify").replace("\n", "\n     "))
    check("the way it was started", ("BIOS" if bios else "UEFI") == root("[ -d /sys/firmware/efi ] && echo UEFI || echo BIOS"))
    check("no Setup Assistant in the way", not root("pgrep -f '[s]helf-setup-assistant'"))
    fx = user("busctl --user get-property org.kde.KWin /Effects org.kde.kwin.Effects loadedEffects")
    check("KWin loads Shelf's effects", "shelf-glass" in fx and "org.shelf.missioncontrol" in fx, fx)
    user("pkill -f shelf-setup-assistant")

    for app, process in (("terminal", "shelf-terminal"), ("firefox", "firefox")):
        vm("key", NAME, "meta_l-spc")
        time.sleep(1.5)
        vm("type", NAME, app)
        time.sleep(2)
        vm("key", NAME, "ret")
        check(f"Spotlight opens {app}", bool(until(lambda: root(f"pgrep -x {process[:15]}"), 25)))
        time.sleep(12 if app == "firefox" else 5)
        picture(app)
    said = user("shelf-report")
    vm("get", NAME, "/home/guest/shelf-report.txt", out / "shelf-report.txt", must=False)
    report = (out / "shelf-report.txt").read_text() if (out / "shelf-report.txt").exists() else ""
    check("shelf-report writes a report that can be read", "shelf-shell" in report and "nomodeset" in report if basic else "shelf-shell" in report, said.splitlines()[0] if said else "nothing")
    check("the guide lies on the desktop", "About this stick.txt" in user("ls ~/Desktop"))

    # --- the computer it runs on
    disks = root("for d in /dev/vda /dev/vda?; do echo $d $(blockdev --getro $d); done")
    check("the computer's disk is read-only, each part of it", len(disks.splitlines()) == 7 and all(x.endswith(" 1") for x in disks.splitlines()), disks.replace("\n", ", "))
    check("nothing of it is mounted, no swap, no RAID", not root("grep -E '/dev/(vd|md)' /proc/mounts /proc/swaps; grep ^md /proc/mdstat"))
    check("Finder isn't offered it", root("udevadm info /dev/vda3 | grep -c UDISKS_IGNORE=1") == "1")
    check("not even an administrator's mistake writes on it", "fail" in root("mount /dev/vda3 /mnt 2>&1 && touch /mnt/x 2>/dev/null || echo fail; umount /mnt 2>/dev/null"))
    check("only its own network service runs", root("systemctl is-active NetworkManager systemd-networkd systemd-timesyncd | tr '\\n' ' '").split() == ["active", "inactive", "inactive"])
    if not bios:
        var = "/sys/firmware/efi/efivars/HibernateLocation-8cf2644b-4b0b-428f-9387-6d876050dc67"
        root(f"printf '\\007\\000\\000\\000{{}}' > {var}")   # the mark of a system that sleeps on the disk, for the next start

    hint = "loginctl show-session $(loginctl show-user guest -p Display --value) -p LockedHint --value"
    root("loginctl lock-sessions")
    check("it locks", bool(until(lambda: root(hint) == "yes", 15)))
    time.sleep(3)
    picture("lock")
    vm("type", NAME, "shelf")
    vm("key", NAME, "ret")
    check("the password \"shelf\" unlocks it", bool(until(lambda: root(hint) == "no", 15)))

    def clocks():   # the difference between the running system and the computer's clock, in hours; it must stay as it was
        return round((int(root("date +%s")) - int(root("cat /sys/class/rtc/rtc0/since_epoch"))) / 3600)
    offset = -round(time.localtime().tm_gmtoff / 3600)
    check("the time is right and the computer's clock untouched", abs(int(root("date +%s")) - time.time()) < 60 and clocks() == offset, f"{clocks()} h apart, as Windows leaves it")
    if long:
        time.sleep(780)   # the kernel sets the clock every eleven minutes, if a time service asks for it
        check("the computer's clock after 13 minutes", clocks() == offset, f"{clocks()} h apart")
    faults = root("journalctl -b --no-pager -o cat | grep -E 'TypeError|ReferenceError|Unable to assign|Unregistered output type|dumped core|Out of memory|is not a type|No space left' | grep -v guest-exec | sort | uniq -c | head -8")
    check("no errors of Shelf's in the journal", not faults, faults)
    units = user("systemctl --user --failed --plain --no-legend --no-pager; systemctl --failed --plain --no-legend --no-pager")
    check("no failed services", not units, units)
    (out / "journal.txt").write_text(root("journalctl -b --no-pager -o short-precise | grep -v qemu-ga"))

    if not bios:   # does the mark survive a whole start of the stick?
        root("systemctl reboot")
        time.sleep(15)
        vm("key", NAME, *(["down", "ret"] if basic else ["ret"]), must=False)
        rig.wait_agent(NAME, 240)
        until(lambda: journal("^login: desktop"), 150, 2)
        check("another start: nothing is left of the first", "firefox" not in root("ls -A /home/guest/.mozilla /home/guest/.config 2>/dev/null").split() and not root("ls /home/guest/shelf-report.txt 2>/dev/null"))
        check("a system that sleeps on the disk can still wake", root(f"test -e {var} && echo there") == "there")
    rig.stop(NAME)
    same = subprocess.run([rig.ROOT / "bin/qemu-img", "compare", machine / "disk.qcow2", rig.IMAGES / "live-disk.qcow2"], env=rig.ENV, capture_output=True, text=True)
    check("the computer's disk is the same as before, bit by bit", same.returncode == 0, (same.stdout + same.stderr).strip())
    print("RESULT " + ("ok" if not failures else f"{len(failures)} failed: " + "; ".join(failures)))
    return bool(failures)


def parse(options):
    known, i = {}, 0
    while i < len(options):
        key = options[i][2:].replace("-", "_")
        if key == "bios":
            known[key] = True
            i += 1
        elif key in ("card", "card2", "res", "mem", "cpus", "heads"):
            known[key] = int(options[i + 1]) if options[i + 1].isdigit() else options[i + 1]
            i += 2
        else:
            sys.exit(__doc__)
    return known


if __name__ == "__main__":
    a = sys.argv[1:]
    try:
        if a[:1] == ["build"] and len(a) == 3:
            build(a[1], a[2])
        elif a == ["disk"]:
            disk()
        elif a[:1] == ["check"] and len(a) >= 3:
            sys.exit(try_it(a[1], a[2], a[3:]))
        else:
            sys.exit(__doc__)
    except rig.Error as e:
        sys.exit(f"live.py: {e}")
