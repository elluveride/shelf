#!/usr/bin/env bash
# make-base.sh: build a BLANK Arch Linux UEFI VM disk, like a minimal archinstall result.
#
#   sudo bash tools/vm/make-base.sh            (run as root inside WSL2 'archlinux' or any Arch host)
#
# Result: $VM_DIR/base.qcow2 (40 GB sparse) + $VM_DIR/id_ed25519 (automation SSH key).
#   GPT: 1 GiB ESP (FAT32, mounted at /boot, systemd-boot) + ext4 root, as archinstall lays it out.
#   Packages: base linux linux-firmware sudo openssh iwd nano (no base-devel, no desktop, no NetworkManager).
#   Network: systemd-networkd (DHCP on every en*/eth* link) + systemd-resolved + iwd enabled, which is what
#     archinstall's "copy ISO network configuration" leaves behind. Locale en_US.UTF-8, timezone UTC, keymap us.
#   User 'tester' (password 'tester', wheel, sudo WITH password via /etc/sudoers.d/00_tester like archinstall).
#   Root is locked. sshd enabled; tester accepts $VM_DIR/id_ed25519.pub (key-only automation path).
#
# Why loop devices and not the Arch ISO: WSL2's kernel has loop devices (no nbd module), so the disk is built
# directly with pacstrap onto a sparse raw file attached via per-partition offset loops (WSL has no udev, so
# 'losetup -P' partition nodes are unreliable), then converted to qcow2. Fast (~2-4 min) and fully scripted;
# no ISO serial-console scraping needed.
#
# Environment: VM_DIR (default /root/shelf-vm), DISK_GB (40), FORCE=1 to overwrite an existing base.qcow2,
#              MIRROR (optional pacman Server= line for the guest), SERIAL_CONSOLE=0 to omit console=ttyS0.
set -Eeuo pipefail

VM_DIR=${VM_DIR:-/root/shelf-vm}
DISK_GB=${DISK_GB:-40}
OUT="$VM_DIR/base.qcow2"
WORK="$VM_DIR/work"
RAW="$WORK/base.raw"
MNT="$WORK/mnt"
PKGS=(base linux linux-firmware sudo openssh iwd nano)

[ "$(id -u)" -eq 0 ] || { echo "run as root" >&2; exit 1; }
for c in pacstrap arch-chroot sgdisk mkfs.fat mkfs.ext4 losetup qemu-img ssh-keygen; do
  command -v "$c" >/dev/null || { echo "missing $c: pacman -S arch-install-scripts gptfdisk dosfstools e2fsprogs qemu-img openssh" >&2; exit 1; }
done
if [ -e "$OUT" ] && [ "${FORCE:-0}" != 1 ]; then echo "$OUT exists (FORCE=1 to rebuild)"; exit 0; fi

mkdir -p "$VM_DIR" "$WORK" "$MNT"
[ -f "$VM_DIR/id_ed25519" ] || ssh-keygen -q -t ed25519 -N '' -C shelf-vm-automation -f "$VM_DIR/id_ed25519"

LOOPS=()
cleanup() {
  set +e
  umount -R "$MNT" 2>/dev/null
  for l in "${LOOPS[@]}"; do losetup -d "$l" 2>/dev/null; done
}
trap cleanup EXIT

echo "==> sparse ${DISK_GB} GB raw disk + GPT"
rm -f "$RAW"
truncate -s "${DISK_GB}G" "$RAW"
sgdisk -Z -n1:2048:+1G -t1:EF00 -c1:EFI -n2:0:0 -t2:8300 -c2:root "$RAW" >/dev/null
part_geom() {  # part_geom <n> -> "offset_bytes size_bytes"
  local first last
  first=$(sgdisk -i "$1" "$RAW" | awk '/First sector/ {print $3}')
  last=$(sgdisk -i "$1" "$RAW" | awk '/Last sector/ {print $3}')
  echo "$((first * 512)) $(((last - first + 1) * 512))"
}
read -r esp_off esp_size < <(part_geom 1)
read -r root_off root_size < <(part_geom 2)
ESP_DEV=$(losetup -f --show -o "$esp_off" --sizelimit "$esp_size" "$RAW"); LOOPS+=("$ESP_DEV")
ROOT_DEV=$(losetup -f --show -o "$root_off" --sizelimit "$root_size" "$RAW"); LOOPS+=("$ROOT_DEV")
mkfs.fat -F32 -n EFI "$ESP_DEV" >/dev/null
mkfs.ext4 -q -F -L root "$ROOT_DEV"
ROOT_UUID=$(blkid -s UUID -o value "$ROOT_DEV")
ESP_UUID=$(blkid -s UUID -o value "$ESP_DEV")
ROOT_PARTUUID=$(sgdisk -i 2 "$RAW" | awk -F': ' '/Partition unique GUID/ {print tolower($2)}')
mount "$ROOT_DEV" "$MNT"
mkdir -p "$MNT/boot"
mount -o fmask=0077,dmask=0077 "$ESP_DEV" "$MNT/boot"

echo "==> pacstrap ${PKGS[*]}"
# Several mirrors (like the ISO's reflector-generated list) so one slow CDN edge can't sink the build; the same list
# goes into the guest.
{
  [ -n "${MIRROR:-}" ] && printf 'Server = %s\n' "$MIRROR"
  for m in https://arch.mirror.constant.com https://mirror.rackspace.com/archlinux https://geo.mirror.pkgbuild.com \
           https://fastly.mirror.pkgbuild.com https://mirrors.mit.edu/archlinux; do printf 'Server = %s/$repo/os/$arch\n' "$m"; done
} >"$WORK/mirrorlist"
sed "s#^Include = /etc/pacman.d/mirrorlist#Include = $WORK/mirrorlist#" /etc/pacman.conf >"$WORK/pacman.conf"
for try in 1 2 3; do
  pacstrap -C "$WORK/pacman.conf" -K "$MNT" "${PKGS[@]}" >"$WORK/pacstrap.log" 2>&1 && break
  [ $try -lt 3 ] || { tail -30 "$WORK/pacstrap.log"; exit 1; }
  echo "    pacstrap attempt $try failed (network?); retrying"; sleep 10
done
cp "$WORK/mirrorlist" "$MNT/etc/pacman.d/mirrorlist"

echo "==> configure"
# genfstab would see loop devices: write the fstab by UUID, as archinstall does.
cat >"$MNT/etc/fstab" <<EOF
# <file system> <dir> <type> <options> <dump> <pass>
UUID=$ROOT_UUID / ext4 rw,relatime 0 1
UUID=$ESP_UUID /boot vfat rw,relatime,fmask=0077,dmask=0077,codepage=437,iocharset=ascii,shortname=mixed,utf8,errors=remount-ro 0 2
EOF
echo shelf-vm >"$MNT/etc/hostname"
sed -i 's/^#en_US.UTF-8 UTF-8/en_US.UTF-8 UTF-8/' "$MNT/etc/locale.gen"
echo 'LANG=en_US.UTF-8' >"$MNT/etc/locale.conf"
echo 'KEYMAP=us' >"$MNT/etc/vconsole.conf"
ln -sf /usr/share/zoneinfo/UTC "$MNT/etc/localtime"
cat >"$MNT/etc/systemd/network/20-wired.network" <<'EOF'
[Match]
Name=en* eth*

[Network]
DHCP=yes
EOF
ln -sf /run/systemd/resolve/stub-resolv.conf "$MNT/etc/resolv.conf"

kver=$(ls "$MNT/usr/lib/modules" | head -1)
cmdline="root=PARTUUID=$ROOT_PARTUUID zswap.enabled=0 rw rootfstype=ext4"
[ "${SERIAL_CONSOLE:-1}" = 1 ] && cmdline="$cmdline console=ttyS0,115200 console=tty1"

arch-chroot "$MNT" /bin/bash -e <<EOF
locale-gen >/dev/null
systemctl enable systemd-networkd systemd-resolved iwd sshd systemd-timesyncd >/dev/null 2>&1
passwd -l root >/dev/null
useradd -m -G wheel -s /bin/bash tester
echo 'tester:tester' | chpasswd
# archinstall writes a per-user sudoers drop-in; password required (no NOPASSWD).
echo 'tester ALL=(ALL) ALL' > /etc/sudoers.d/00_tester
chmod 440 /etc/sudoers.d/00_tester
install -d -m700 -o tester -g tester /home/tester/.ssh
# The chroot sees the WSL host's /sys: autodetect would pick Hyper-V modules and drop virtio. Skip it for the
# first images; mkinitcpio.conf keeps autodetect, so a later 'mkinitcpio -P' inside the VM is normal.
mkinitcpio -k $kver -g /boot/initramfs-linux.img -S autodetect >/dev/null 2>&1
mkinitcpio -k $kver -g /boot/initramfs-linux-fallback.img -S autodetect >/dev/null 2>&1
bootctl install --esp-path=/boot --no-variables >/dev/null 2>&1
EOF
install -m600 -o 1000 -g 1000 "$VM_DIR/id_ed25519.pub" "$MNT/home/tester/.ssh/authorized_keys"
mid=$(cat "$MNT/etc/machine-id" 2>/dev/null || echo arch)
cat >"$MNT/boot/loader/loader.conf" <<'EOF'
timeout 3
#console-mode keep
EOF
cat >"$MNT/boot/loader/entries/${mid}_linux.conf" <<EOF
# Created by: make-base.sh (archinstall layout)
title   Arch Linux (linux)
linux   /vmlinuz-linux
initrd  /initramfs-linux.img
options $cmdline
EOF
cat >"$MNT/boot/loader/entries/${mid}_linux-fallback.conf" <<EOF
# Created by: make-base.sh (archinstall layout)
title   Arch Linux (linux-fallback)
linux   /vmlinuz-linux
initrd  /initramfs-linux-fallback.img
options $cmdline
EOF
[ -f "$MNT/boot/EFI/BOOT/BOOTX64.EFI" ] || { echo "systemd-boot not installed to the ESP" >&2; exit 1; }
sync
cleanup
LOOPS=()

echo "==> qcow2"
qemu-img convert -f raw -O qcow2 "$RAW" "$OUT.tmp"
mv "$OUT.tmp" "$OUT"
rm -f "$RAW"
qemu-img info "$OUT" | grep -E 'virtual size|disk size'
echo "base ready: $OUT"
