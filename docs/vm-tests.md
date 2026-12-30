# Shelf in virtual machines

A fresh Arch, Shelf's packages, a login and a tour of the desktop, without root on this computer and without a window on its screen
(IDEA2.0.md 10.1, 1). What virtual machines can't show: faults of real graphics drivers, batteries, lids, touchpads, Wi-Fi, Bluetooth.
Everything here draws with the processor (llvmpipe).

`tools/vm/` is the older rig, for the installer in WSL and with root. This one is `tools/dev/vm/`.

## Running it

QEMU lies unpacked in `~/.cache/shelf-dev/vm/root` (nothing is installed), images and machines beside it. One machine runs at a time,
with idle priority, at most 4 processors and 6 GB, no host graphics card, no host folder, user networking.

```sh
cd tools/dev/vm
./vm.py base                              # once: Arch's cloud image, checksum and signature checked, updated. 2 to 3 minutes
./vm.py new a; ./vm.py start a            # a fresh machine, 15 s. Account tester, password tester
./vm.py shelf a                           # Shelf's packages from ~/.cache/shelf-dev/pkgs, with install-shelf.sh's command. 5 minutes
./vm.py run a 'systemctl enable sddm NetworkManager; systemctl disable systemd-networkd'
./vm.py freeze a shelf                    # keep it as the image "shelf"

./check.py OUT shelf                      # the test: 3 to 4 minutes, ends in RESULT ok
./check.py OUT shelf --card qxl --bios --mem 3072 --cpus 2 --res 1024x768

./vm.py run a --user CMD                  # in tester's session;  put, get, shot, key, type, click, stop, rm, list: vm.py --help
```

A folder of images made from another image needs that one: never change or delete `arch.qcow2` while others build on it.

- **CachyOS:** `vm.py put a cachyos.sh /root/cachyos.sh; vm.py run a bash /root/cachyos.sh` in a fresh machine, before `vm.py shelf`.
- **Two displays:** put `video=Virtual-2:1280x720e` on the kernel's command line and start with `--heads 2`; `vm.py shot a x.png 1` shows
  the second one.
- **From the sources:** copy a source tree in and run `install.sh` as tester, with `SHELF_NO_REBOOT=1`. It asks for the password with
  `sudo -v`: a file in `/etc/sudoers.d` with `Defaults:tester !authenticate` answers that.
- **Packages for somebody else:** `free-packages.sh OUT` builds them without Apple's files and checks them
  (`tools/check-free-packages.py`). The usual packages must not leave the owner's computer.

`check.py` signs in on the login screen as a new user, looks whether the picture is really there, whether KWin loaded Shelf's effects and
title bars, uses Spotlight, locks and unlocks, signs out and in, restarts, signs in again, and reads the journal for errors, crashes and
failed services. The second login matters: only from then on does KWin start early (`session/startshelf`).

## Results, 29 December 2026

Arch with KWin 6.8.4-3, Qt 6.12.1-2, Mesa 26.3.3, Linux 7.3.11; Shelf's packages were built against KWin 6.8.4-1 and Qt 6.12.1-1. Times are
from the password to the drawn desktop: first login of a new account / second login / after a restart, on a busy computer.

| Machine | Result | Seconds |
|---|---|---|
| r742 as packaged, virtio-gpu, UEFI | **fails**: the login leads to a Plasma without a desktop; with Shelf chosen by hand, a black screen at every login | |
| virtio-gpu, UEFI, 1440x900, 4 processors, 6 GB | ok | 6.0 / 1.4 / 1.7 |
| virtio-gpu, 1024x768, 2 processors, 3 GB | ok | 10.7 / 2.7 / 3.7 |
| virtio-gpu, BIOS | ok | 10.9 / 3.7 / 5.8 |
| QXL, UEFI | ok | 8.8 / 2.3 / 2.8 |
| QXL, BIOS, 1024x768, 2 processors, 3 GB | ok | 12.5 / 2.8 / 4.6 |
| standard VGA (no render node) | ok | 11.6 / 2.5 / 4.3 |
| virtio-gpu, two displays (looked at, not `check.py`) | ok; KWin gives a display without a size 2.7x | |
| virtio-gpu, 2880x1800 at 2x (looked at) | ok | |
| packages without Apple's files | ok, stand-in icons and symbols | 5.7 / 1.7 / 1.7 |
| `install.sh`, sources without Apple's files and without .git | ok, 167 of 167 tests in the machine | 2.6 / 1.5 / 1.7 |
| CachyOS' repositories (x86-64-v3) and kernel, KWin 6.8.4-3.1, Qt 6.12.1-2.1 | ok, glass, title bars and Mission Control load | 5.3 / 1.4 / 1.8 |

All but the first row are with the fixes of branch gg-desk, the last two also with gg-controls. In the rows from the second to the
seventh the changed files were put into r742's packages; the rows below them are whole packages.

**When KWin is another version than the packages were built against** (tried by changing the version in the plugins): KWin says "was built for
a different version of KWin and needs to be rebuilt" in the journal and leaves the glass and Genie out. The desktop, title bars, Mission
Control, Dock and Spotlight work; panels are see-through without blur. A new package release of the same KWin (6.8.4-1 to 6.8.4-3) changes
nothing. With an older KWin pacman refuses the packages.

**Software drawing:** KWin runs without its animations there, so Genie isn't loaded.

**The Plasma session** needs the package `plasma-desktop`, which nothing installs: without it, choosing Plasma ends on a black screen. With it, it
works after a Shelf session, KRunner's keys included.

**Not tried:** any real graphics card, sound that can be heard, Wi-Fi and Bluetooth, suspend, Flatpak apps.

## The test release, 30 December 2026

`tools/dev/vm/test-release.sh OUT` (`--again` compiles only what changed): packages without Apple's files, their sources, the licence, README
and install script. `clean-sources.py` takes the plans and the owner's name out of the sources before anything is built from them.
Its own build passes 174 of 174 tests, with this computer's Shelf, home and graphics card hidden.

| Tried, as the README says | Result |
|---|---|
| CachyOS from its own installer (Plasma with its own login screen, Btrfs, fish), Limine, NVIDIA's packages and module options from the repositories, no such card: install, login, Setup Assistant, apps, lock, restart, Plasma, `shelf-report` and `shelf-uninstall` on a text console, restart | ok; installed in 47 s; NVIDIA's packages, module options and login screen untouched; after the removal only the snapshots in the boot menu are new |
| the same with systemd-boot, and power cut in the middle of a login | ok; the next login knows of the failed start |
| `install.sh` with its questions answered by hand | ok; Return is right for all of pacman's |
| the sources' `install.sh`, then `shelf-uninstall`: bare Arch, and Arch with Plasma and SDDM (GRUB; the packages were finished ones) | ok; back to the text login, or to Plasma. Plymouth itself leaves `/etc/plymouth/plymouthd.confe` behind |
| r742, used, to r808 and back (`update.sh`) | ok |

Not tried: CachyOS' graphical installer, GRUB and rEFInd on CachyOS, starting from a snapshot, a real NVIDIA card.

## What Apple's files are in the packages

From r742 (`tools/check-free-packages.py ~/.cache/shelf-dev/pkgs`):

- `shelf-icons`: all of it, 2020 pictures in `/usr/share/shelf/icons` (231 of them unchanged copies, the rest scaled).
- `shelfkit` (`libshelfkit.so`), `shelf-preview`, `shelf-textedit`, `shelf-terminal`, `shelf-archive-utility`: the symbols of
  `apple-assets/symbols`, compiled in.
- `shelf-terminal`: `/usr/share/shelf/fastfetch/apple.txt`, Apple's logo in block characters. Builds without the assets get Shelf's mark.

Fonts, wallpapers, sounds, pointers and account pictures are in no package; `shelf-assets` puts them into the home folder.
Without `apple-assets/` every symbol in use has a free drawing, and the packages bring Shelf's own icons, wallpapers, sounds, account
pictures and pointers ([icons.md](icons.md)). `tools/check-free-packages.py` compares by content: hashes of Apple's files, outlines at any
size and pictures scaled or saved again, also inside programs. It doesn't find a picture that was cut or recoloured, or a symbol traced by hand.
