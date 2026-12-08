# Shelf installer test VM (QEMU/KVM in WSL2)

Tests `install.sh` the way the owner will run it: on a **blank** Arch Linux (what archinstall's minimal profile
leaves), as a normal sudo user, unattended, through the reboot, to the Shelf login screen and desktop.
Everything runs as root inside the WSL2 distro `archlinux`; images and logs live in `/root/shelf-vm/`
(never in git, never on `/mnt/c`).

## One-time host setup (WSL, as root)

    pacman -S --needed qemu-base qemu-img qemu-hw-display-virtio-vga qemu-hw-display-virtio-gpu \
      qemu-hw-display-virtio-gpu-pci edk2-ovmf arch-install-scripts dosfstools e2fsprogs gptfdisk openssh expect

`/dev/kvm` must exist (WSL2 on Windows 11 with nested virtualisation: it does by default).

## 1. Base image: `make-base.sh` (~3-10 min, mostly downloads)

    bash tools/vm/make-base.sh            # FORCE=1 to rebuild

Builds `/root/shelf-vm/base.qcow2` (40 GB sparse, ~1.5 GB used) with pacstrap onto loop devices:
GPT with a 1 GiB ESP at `/boot` + ext4 root, systemd-boot, `base linux linux-firmware sudo openssh iwd nano`,
systemd-networkd + systemd-resolved + iwd (archinstall's "copy ISO network config"), en_US.UTF-8, UTC.
User `tester` / password `tester`, in `wheel`, sudo **with** password (`/etc/sudoers.d/00_tester`), root locked,
sshd with the automation key `/root/shelf-vm/id_ed25519`. The kernel command line also carries
`console=ttyS0,115200 console=tty1` so the serial log captures boot (`SERIAL_CONSOLE=0` to omit).

Why loop devices instead of driving the Arch ISO: WSL2's kernel has loop devices but no nbd, and pacstrap onto a
loop-mounted raw file is fully scriptable. Partitions are attached as offset loops because WSL has no udev
(`losetup -P` partition nodes are unreliable). The chroot sees the WSL host's `/sys`, so the first initramfs is
built with `-S autodetect` (otherwise it would autodetect Hyper-V modules and miss virtio); `mkinitcpio.conf`
itself is untouched, so install.sh's Plymouth step regenerates normally inside the VM.

## 2. End-to-end run: `run-install.sh` (~20-30 min)

    setsid nohup bash tools/vm/run-install.sh all >/dev/null 2>&1 </dev/null &
    tail -f /root/shelf-vm/logs/run-*.log

Steps: fresh qcow2 overlay on the base (the base is never modified) -> boot headless (6 vCPU, 6 GB, KVM,
OVMF, `virtio-vga` 1440x900 so KWin gets a DRM device and renders with llvmpipe, usb-tablet, user networking with
ssh on 127.0.0.1:2222, QMP socket `/root/shelf-vm/qmp.sock`, serial log) -> copy `SHELF_SRC` to `~/shelf-src`
(tar over ssh, no `.git`/build dirs) and the asset pack to `~/shelf-src/apple-assets` (next to install.sh, as the
owner keeps it) -> `bash ~/shelf-src/install.sh` over `ssh -tt`; `expect` types the sudo password when sudo
prompts (tester has no NOPASSWD) -> install.sh reboots itself -> wait for ssh and `systemctl is-active sddm`
-> `vm-login.png` -> click the greeter, type `tester`, Enter via QMP `send-key` -> wait for `kwin_wayland`
+ 60 s -> `vm-desktop.png`.

| Variable | Default |
|---|---|
| `SHELF_SRC` | `/mnt/c/Users/tanne/Documents/MacArch/wt-merge` |
| `SHELF_ASSETS_DIR` | `/mnt/c/Users/tanne/Documents/MacArch/shelf/apple-assets` (`''` = test without a pack) |
| `SHOTS` | `/mnt/c/Users/tanne/Documents/MacArch/screenshots` (`vm-*.png`) |
| `VM_CPUS` / `VM_MEM` / `RES` | `6` / `6144` / `1440x900` |
| `INSTALL_ENV` | extra env for install.sh, e.g. `"SHELF_SKIP_CHECK=1 SHELF_SKIP_BROWSER=1"` |
| `KEEP_OVERLAY=1` | reuse the existing overlay (resume after fixing something) |

Single steps for debugging: `run-install.sh boot | copy | install | wait-sddm | login | shot NAME | stop`,
`run-install.sh ssh 'journalctl -b -p warning --no-pager'`. Raw QMP: `python3 tools/vm/qmp.py
/root/shelf-vm/qmp.sock screendump x.png | type TEXT | key ret | click X Y`.

Logs: `/root/shelf-vm/logs/run-<ts>.log` (harness), `install-<ts>.log` (full install.sh transcript),
`serial-<ts>.log` (kernel/systemd console). In the VM, install.sh also logs to `~/.local/state/shelf/`.

## Timing (measured: 12-core host, VM 6 vCPU/6 GB, KVM, Dec 2026)

- `make-base.sh`: ~10 min the first time (pacstrap download-bound; one CDN edge stalled, hence the mirror list
  and retries), qcow2 2.6 GB.
- Boot to ssh: ~20 s.
- install.sh: preflight + `pacman -Syu` + ~715 MB of packages ~3 min; makepkg (592 ninja steps + 26 ctest tests)
  ~7.5 min; asset import ~1 min; then SF font download, services, Zen Flatpak, Plymouth (not yet measured, see
  below). Expect ~20-30 min for the whole run.

## Disk space: read this first

WSL's `/` shows ~1 TB free, but it lives in `%LOCALAPPDATA%\wsl\{...}\ext4.vhdx` on C:. A full run writes
~12-15 GB into the overlay (packages, pacman cache, the RelWithDebInfo build tree, debug package, Flatpak
runtime). When C: filled up during a run, the vhdx could not grow and the **whole WSL VM crashed** (all distros,
all agents), twice. `run-install.sh` therefore refuses to boot when C: has less than `MIN_HOST_FREE_GB`
(20) free; `IGNORE_SPACE=1` overrides it for small jobs such as `test-bootentry.sh`. Deleting files inside WSL
does not shrink the vhdx (that needs `wsl --shutdown` + `Optimize-VHD`/diskpart, an owner action).

## Quick check: `test-bootentry.sh` (~1 min, tiny writes)

    IGNORE_SPACE=1 bash tools/vm/test-bootentry.sh [path/to/install.sh]

Boots a fresh overlay of the blank base and runs install.sh's real `backup_file`/`add_cmdline` functions and
its loader-entry block as `tester`, then prints the systemd-boot entries: proves `quiet splash` lands on an
archinstall-style ESP (`/boot`, dmask=0077).

## Notes

- The asset pack is Apple content: it is only copied into the VM disk under `/root/shelf-vm`, never into git.
- Screenshots come from QEMU's `screendump` (PNG), i.e. the real virtio-gpu scanout, not a compositor capture.
- Stop and discard: `run-install.sh stop`; delete `/root/shelf-vm/run.qcow2`.
