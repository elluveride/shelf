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
- **A USB image to try Shelf:** `live.py build PKGS OUT`, then `live.py check SHOTS OUT/shelf-live.iso`, also with `--bios`, `--basic` (the
  menu's second line) or `--card` ([live-usb.md](live-usb.md)).
- **What an installation changes:** `install-check.sh install IMAGE BUILD`, sign in and look, `install-check.sh remove`. It lists what is
  different from before: services, login screen, boot menu, GNOME's settings.
- **Battery, lid, two cards:** `laptop.py laptop OUT IMAGE`, `laptop.py cards OUT IMAGE virtio|std|qxl|vkms`.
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

Not tried: CachyOS' graphical installer, rEFInd on CachyOS, starting from a snapshot, a real NVIDIA card.

## The second round, 30 December 2026 (release 0.8.77.65dded7)

The release passes its own 179 tests. Made from the merged state, checked by content like the one before.

| Tried | Result |
|---|---|
| CachyOS with Limine and NVIDIA's packages: release r820, login, update to 0.8.77, login, `shelf-update --rollback`, 0.8.77 again, `shelf-uninstall`, restart, Plasma | ok; the update takes 11 s; 0.8.77 counts as newer than 0.1.0.r820; NVIDIA's packages and options untouched |
| CachyOS with GRUB (its own installer, Plasma): the sources' `install.sh`, login, `shelf-uninstall`, restart, Plasma | ok; GRUB's options and menu never change, `quiet splash` is there already; CachyOS' boot splash comes back |
| Arch with GRUB, GNOME and GDM, used before: `install.sh`, Shelf chosen in GDM, two logins, GNOME, `shelf-uninstall`, restart, GNOME | ok after the fixes below; GDM, the services and GRUB's menu are as before. Settings files of KDE's in `~/.config` and the packages that came along stay, as `shelf-uninstall` says |

In both `install.sh` rows the packages were finished ones: nothing was compiled in the machine.

Found and fixed: "Plasma" in GDM's list led to a black screen where `plasma-desktop` isn't installed (it is left out now, until it is);
GNOME stayed dark and GTK 3 apps without their menus after the uninstall; `shelf-uninstall` left `quiet splash` in GRUB's options when a
comment there had the words, and made the menu anew in `/boot/grub` only; `shelf-gpu-verify` said that a graphics card draws where the
processor did. An account that used Shelf before 0.8.77 has no note of what GNOME's settings were, so they stay as they are.

| The USB image (`live.py check`) | Seconds from switching on to the desktop |
|---|---|
| virtio-gpu, UEFI, 4 processors, 6 GB | 24 |
| virtio-gpu, BIOS, 2 processors, 4 GB | 21 |
| basic graphics (the menu's second line), standard VGA, UEFI | 28 |
| basic graphics, standard VGA, BIOS, 1024x768 | 25 |
| QXL, UEFI | 24 |

It is started beside a disk with an ext4 that wasn't unmounted, swap, half a RAID and a root partition by its type. All five rows
end in RESULT ok: that disk is the same afterwards, bit by bit, and a clock in local time stays as it is (looked at once more after 13
minutes in the BIOS row only). The mark of a hibernated system is still there after another start of the stick (UEFI only).
The stick is a virtual one, as fast as this computer's disk, so a real one takes longer. Not tried: any real computer or stick, Rufus and
Etcher, Ventoy or GRUB starting the image as a file, Secure Boot, Wi-Fi, sound.

Found in the image's journal and fixed after it was made: Shelf's portal refused every question about where window buttons go, so GTK 4
couldn't hear from it that they belong on the left. It matters only with "Use Shelf's colors in other apps" on, which it isn't on the stick.
The image and the release 0.8.77 still have the fault. With the repaired shell put into the running image the portal answers; a GTK 4 window
wasn't looked at there.

| `laptop.py` | Result |
|---|---|
| Battery (the kernel's `test_power`): 64, 9, 4 % and charging | in the menu bar; a notice at 10 %, Plasma's "will hibernate in 60 seconds" at 4 % |
| Lid closed (`uinput`) | the computer sleeps and is locked afterwards; the password opens it. The sleep is the kernel's test mode (five seconds, devices stay on), because a virtual machine doesn't come back from a real one |
| A second card with a screen: virtio, standard VGA, QXL | ok: both screens, a window moved between them, KWin keeps Vulkan, login with the card gone |
| A second card that can't draw (`vkms`), as a USB dock | ok |

All of it is drawn by the processor. It says nothing about real drivers copying pictures between cards, a built-in screen that goes off with the lid
while a second one is on (Plasma goes by the kind of plug, and a virtual screen has none), or a real sleep.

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
