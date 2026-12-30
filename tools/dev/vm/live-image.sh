#!/bin/bash
# A bootable USB image to try Shelf without installing it. archiso needs root, so this runs inside a virtual machine, as root, in a
# fresh Arch (40 GB disk, 15 to 30 minutes). All of it, and the start of the image from a virtual stick: tools/dev/vm/live.py.
#   vm.py put live OUT/build/pkgs/*.zst /root/pkgs/           packages without Apple's files (free-packages.sh), never the usual ones
#   vm.py put live tools/dev/vm/live-image.sh /root/; vm.py run live bash /root/live-image.sh
# The live system keeps nothing: everything is gone after a restart. It leaves the computer alone (docs/live-usb.md, "What it doesn't
# touch"): no disk of the computer is mounted, and they are read-only; no clock, no firmware settings.
#   live-image.sh --profile RELENG OUT     only writes the archiso profile, from archiso's "releng" (tools/tests/test_live_image.py)
set -e

profile() {   # RELENG OUT
cp -r "$1" "$2"
cd "$2"
printf '\n[shelf]\nSigLevel = Optional TrustAll\nServer = file:///root/repo\n' >> pacman.conf
# What the installation medium has for rescuing and installing stays out. The second part is what install.sh adds to the packages'
# dependencies (RUNTIME_PKGS in tools/setup-steps.sh).
cat > packages.x86_64 <<'P'
base
linux
linux-firmware
amd-ucode
intel-ucode
mkinitcpio
mkinitcpio-archiso
syslinux
sof-firmware
alsa-firmware
wireless-regdb
sudo
nano
less
curl
pciutils
usbutils
dosfstools
exfatprogs
ntfs-3g
qemu-guest-agent
mesa
mesa-utils
vulkan-tools
vulkan-radeon
vulkan-intel
vulkan-nouveau
intel-media-driver
power-profiles-daemon
firefox
shelf-desktop

networkmanager
bluez
bluez-utils
pipewire
pipewire-pulse
pipewire-alsa
pipewire-jack
wireplumber
xdg-user-dirs
xdg-utils
noto-fonts
noto-fonts-emoji
noto-fonts-cjk
inter-font
ttf-jetbrains-mono
7zip
libheif
ffmpeg
librsvg
flatpak
fish
fastfetch
sddm
xorg-server
kvantum
breeze
breeze-icons
ddcutil
brightnessctl
P
cat > profiledef.sh <<'P'
#!/usr/bin/env bash
# shellcheck disable=SC2034
iso_name="shelf-live"
iso_label="SHELF_LIVE"
iso_publisher="Shelf"
iso_application="Shelf, to try without installing"
iso_version="1"
install_dir="arch"
buildmodes=('iso')
bootmodes=('bios.syslinux' 'uefi.systemd-boot')
pacman_conf="pacman.conf"
airootfs_image_type="squashfs"
# zstd: a little bigger than archiso's xz, but programs start several times faster from a stick
airootfs_image_tool_options=('-comp' 'zstd' '-Xcompression-level' '19' '-b' '1M')
file_permissions=(
  ["/etc/shadow"]="0:0:400"
  ["/etc/gshadow"]="0:0:400"
  ["/etc/sudoers.d"]="0:0:750"
  ["/etc/NetworkManager/dispatcher.d/50-live-clock"]="0:0:755"
)
P

# --- The boot menus. The stick stays in (copytoram=n: a computer with 8 GB would lose a third of it), and half of the memory may be
# written to (archiso's own 256 MB are full after one Flatpak). nomodeset: only the firmware's picture, drawn by the processor.
local where='archisobasedir=%INSTALL_DIR%' boot='/%INSTALL_DIR%/boot/%ARCH%'
local opts='copytoram=n cow_spacesize=50% %KERNEL_PARAMS%'
local title='Shelf, to try (nothing is installed)' basic='Shelf with basic graphics (if the screen stays black)'
rm -rf efiboot/loader/entries syslinux grub; mkdir -p efiboot/loader/entries syslinux grub
printf 'timeout 8\ndefault 01-shelf.conf\n' > efiboot/loader/loader.conf
entry() { printf 'title    %s\nsort-key %s\nlinux    %s\ninitrd   %s\noptions  %s\n' "$2" "$1" "$boot/vmlinuz-linux" "$boot/initramfs-linux.img" "$where archisosearchuuid=%ARCHISO_UUID% $opts$3"; }
entry 01 "$title" > efiboot/loader/entries/01-shelf.conf
entry 02 "$basic" ' nomodeset' > efiboot/loader/entries/02-shelf-basic.conf
cat > syslinux/syslinux.cfg <<P
UI vesamenu.c32
MENU TITLE Shelf
MENU CLEAR
DEFAULT shelf
TIMEOUT 80

LABEL shelf
MENU LABEL $title
LINUX $boot/vmlinuz-linux
INITRD $boot/initramfs-linux.img
APPEND $where archisosearchuuid=%ARCHISO_UUID% $opts

LABEL basic
MENU LABEL $basic
LINUX $boot/vmlinuz-linux
INITRD $boot/initramfs-linux.img
APPEND $where archisosearchuuid=%ARCHISO_UUID% $opts nomodeset vga=791

LABEL off
MENU LABEL Switch off
COM32 poweroff.c32
P
# for GRUB and Ventoy, which start the image as a file
cat > grub/loopback.cfg <<P
search --no-floppy --set=stick --file "\${iso_path}"
probe --set stick_uuid --fs-uuid "\${stick}"
timeout=8
menuentry "$title" {
    linux $boot/vmlinuz-linux $where img_dev=UUID=\${stick_uuid} img_loop="\${iso_path}" $opts
    initrd $boot/initramfs-linux.img
}
menuentry "$basic" {
    linux $boot/vmlinuz-linux $where img_dev=UUID=\${stick_uuid} img_loop="\${iso_path}" $opts nomodeset
    initrd $boot/initramfs-linux.img
}
P

# --- The system: nothing of the installation medium's own, but the hook that takes the hooks below out again
local r=airootfs s=/usr/lib/systemd/system u
mv $r/etc/pacman.d/hooks/zzzz99-remove-custom-hooks-from-airootfs.hook keep.hook
rm -rf $r; mkdir -p $r/etc/pacman.d/hooks
mv keep.hook $r/etc/pacman.d/hooks/zzzz99-remove-custom-hooks-from-airootfs.hook
mkdir -p $r/etc/systemd/{system-generators,system-preset,journald.conf.d,system/{multi-user.target.wants,graphical.target.wants,bluetooth.target.wants}} \
    $r/etc/{sddm.conf.d,sudoers.d,udev/rules.d,mkinitcpio.conf.d,NetworkManager/dispatcher.d}
# without archiso's hooks for a start over the network: they need programs that aren't here
printf 'HOOKS=(base udev microcode modconf archiso archiso_loop_mnt block filesystems keyboard)\nCOMPRESSION="zstd"\nCOMPRESSION_OPTIONS=(-19)\n' > $r/etc/mkinitcpio.conf.d/archiso.conf
printf '[Journal]\nStorage=volatile\n' > $r/etc/systemd/journald.conf.d/volatile-storage.conf
ln -s $s/graphical.target $r/etc/systemd/system/default.target
ln -s $s/sddm.service $r/etc/systemd/system/display-manager.service
ln -s $s/NetworkManager.service $r/etc/systemd/system/multi-user.target.wants/
ln -s $s/NetworkManager-dispatcher.service $r/etc/systemd/system/dbus-org.freedesktop.nm-dispatcher.service
ln -s $s/bluetooth.service $r/etc/systemd/system/bluetooth.target.wants/
ln -s $s/bluetooth.service $r/etc/systemd/system/dbus-org.bluez.service
ln -s $s/power-profiles-daemon.service $r/etc/systemd/system/graphical.target.wants/
# A system without a machine-id switches on at its first start whatever the presets name: systemd-networkd beside NetworkManager
echo 'disable *' > $r/etc/systemd/system-preset/00-live.preset

# --- The computer it runs on is somebody's
# systemd mounts what it finds on the disk it was started from; RAID and LVM put themselves together
ln -s /dev/null $r/etc/systemd/system-generators/systemd-gpt-auto-generator
ln -s /dev/null $r/etc/udev/rules.d/64-md-raid-assembly.rules
ln -s /dev/null $r/etc/udev/rules.d/69-dm-lvm.rules
# These write into the firmware or empty it: the mark of a system that sleeps on the disk, the last crash of the kernel, a boot loader
for u in systemd-hibernate-clear systemd-pstore systemd-boot-random-seed systemd-boot-update systemd-boot-clear-sysfail systemd-tpm2-setup systemd-tpm2-setup-early systemd-firstboot systemd-timesyncd; do
    ln -s /dev/null $r/etc/systemd/system/$u.service
done
# Every disk that isn't on USB: read-only, and Finder doesn't offer it
cat > $r/etc/udev/rules.d/90-shelf-live-disks.rules <<'P'
ACTION!="remove", SUBSYSTEM=="block", KERNEL=="sd*|nvme*|vd*|xvd*|hd*|mmcblk*|pmem*", ENV{ID_BUS}!="usb", ENV{UDISKS_IGNORE}="1", ENV{UDISKS_AUTO}="0", RUN+="/usr/bin/blockdev --setro $devnode"
P
# The right time without a time service: the kernel writes what such a service sets into the computer's clock, in UTC, and Windows is
# hours off afterwards. This sets the running system's only.
cat > $r/etc/NetworkManager/dispatcher.d/50-live-clock <<'P'
#!/bin/sh
[ "$2" = up ] || exit 0
now=$(curl -sI --max-time 10 http://ping.archlinux.org/ | tr -d '\r' | sed -n 's/^[Dd]ate: //p')
[ -z "$now" ] || date -s "$now" >/dev/null
P

# --- The account: guest, password "shelf" (the lock screen asks for one)
echo shelf-live > $r/etc/hostname
echo LANG=en_US.UTF-8 > $r/etc/locale.conf
echo KEYMAP=us > $r/etc/vconsole.conf
ln -s /usr/share/zoneinfo/UTC $r/etc/localtime
printf '[Autologin]\nUser=guest\nSession=shelf\n' > $r/etc/sddm.conf.d/live.conf
echo 'guest ALL=(ALL:ALL) NOPASSWD: ALL' > $r/etc/sudoers.d/guest
printf 'root:x:0:0:root:/root:/usr/bin/bash\nguest:x:1000:1000:Guest:/home/guest:/usr/bin/bash\n' > $r/etc/passwd
printf 'root:!*:14871::::::\nguest:%s:14871::::::\n' "$(openssl passwd -6 shelf)" > $r/etc/shadow
printf 'root:x:0:root\nwheel:x:998:guest\nguest:x:1000:\n' > $r/etc/group
printf 'root:!*::root\nwheel:!*::guest\nguest:!*::\n' > $r/etc/gshadow
mkdir -p $r/etc/skel/.local/share/shelf $r/etc/skel/Desktop
touch $r/etc/skel/.local/share/shelf/setup-assistant.done   # it would say that Shelf is installed
cat > "$r/etc/skel/Desktop/About this stick.txt" <<'P'
This is Shelf, started from the USB stick. Nothing is installed, and the disks of this computer are left alone.
Leave the stick in. When you restart, everything you did here is gone. The password, if one is asked for, is: shelf

Please try: windows and the Dock, Spotlight (Windows key + Space), Control Center, a video in Firefox, a second screen.

Then tell us how it went, also when all is well:
  1. Open Terminal (Windows key + Space, type "terminal", Return).
  2. Type  shelf-report  and press Return. It writes shelf-report.txt into the home folder and sends nothing.
  3. Get that file off this computer BEFORE you restart: onto a second USB stick, or through your mail in Firefox.
Names, networks, addresses and names of files are taken out of it. Please look through it yourself, too.
P
# locale-gen runs in the image at the first package step
cat > $r/etc/pacman.d/hooks/40-locale-gen.hook <<'P'
# remove from airootfs!
[Trigger]
Operation = Install
Type = Package
Target = glibc

[Action]
Description = Generating locales...
When = PostTransaction
Depends = glibc
Depends = sed
Depends = sh
Exec = /bin/sh -c "sed -i 's/#\(en_US\.UTF-8\)/\1/' /etc/locale.gen && locale-gen"
P
}

if [ "${1:-}" = --profile ]; then profile "$2" "$3"; exit; fi
[ "$(systemd-detect-virt)" = kvm ] || { echo "only inside a virtual machine"; exit 1; }
cd /root
pacman -Syu --noconfirm --needed archiso
rm -rf repo profile work out; mkdir repo
cp pkgs/*.pkg.tar.zst repo/; rm -f repo/*-debug-*
repo-add -q repo/shelf.db.tar.gz repo/*.pkg.tar.zst
( profile /usr/share/archiso/configs/releng /root/profile )
mkarchiso -v -w work -o out profile
mv out/*.iso out/shelf-live.iso
( cd out; sha256sum shelf-live.iso > shelf-live.iso.sha256; ls -l )
