#!/bin/bash
# A bootable USB image to try Shelf without installing it. archiso needs root, so this runs inside a virtual machine, as root, in a
# fresh Arch (40 GB disk, 15 to 30 minutes):
#   vm.py new live; vm.py start live; vm.py run live mkdir -p /root/pkgs
#   vm.py put live OUT/build/pkgs/*.zst /root/pkgs/           packages without Apple's files (free-packages.sh), never the usual ones
#   vm.py put live tools/dev/vm/live-image.sh /root/; vm.py run live bash /root/live-image.sh
#   vm.py get live /root/out/shelf-live.iso shelf-live.iso
#   vm.py new try --empty; vm.py start try --usb shelf-live.iso [--bios]
# On a stick: sudo dd if=shelf-live.iso of=/dev/sdX bs=4M conv=fsync   (erases the stick)
# The live system keeps nothing: everything is gone after a restart. It never touches the computer's disks by itself.
set -e
[ "$(systemd-detect-virt)" = kvm ] || { echo "only inside a virtual machine"; exit 1; }
cd /root
pacman -Sy --noconfirm --needed archiso
rm -rf repo profile work out; mkdir repo
cp pkgs/*.pkg.tar.zst repo/; rm -f repo/*-debug-*
repo-add -q repo/shelf.db.tar.gz repo/*.pkg.tar.zst
cp -r /usr/share/archiso/configs/releng profile
cd profile
printf '\n[shelf]\nSigLevel = Optional TrustAll\nServer = file:///root/repo\n' >> pacman.conf
# what the installation medium has for rescuing and installing stays out
cat > packages.x86_64 <<'P'
base
linux
linux-firmware
amd-ucode
intel-ucode
mkinitcpio
mkinitcpio-archiso
syslinux
edk2-shell
memtest86+
memtest86+-efi
efibootmgr
sof-firmware
alsa-firmware
wireless-regdb
sudo
nano
less
pciutils
usbutils
dosfstools
btrfs-progs
ntfs-3g
qemu-guest-agent
mesa
mesa-utils
vulkan-tools
vulkan-radeon
vulkan-intel
vulkan-nouveau
power-profiles-daemon
bluez-utils
noto-fonts-cjk
breeze
breeze-icons
kwrite
shelf-desktop
P
sed -i -e 's/^iso_name=.*/iso_name="shelf-live"/' -e 's/^iso_label=.*/iso_label="SHELF_LIVE"/' -e 's/^iso_publisher=.*/iso_publisher="Shelf"/' \
    -e 's/^iso_application=.*/iso_application="Shelf, to try without installing"/' profiledef.sh
# the boot menus: their name, and a quiet start
grep -rl 'Arch Linux install medium' efiboot grub syslinux 2>/dev/null | xargs -r sed -i 's/Arch Linux install medium/Shelf (nothing is installed)/'
r=airootfs
rm -rf $r/etc/systemd/system/* $r/etc/ssh $r/etc/motd $r/root $r/usr/local/bin/{choose-mirror,Installation_guide,livecd-sound} $r/etc/systemd/network $r/etc/systemd/system-generators $r/etc/xdg/reflector $r/etc/pacman.d/hooks 2>/dev/null || true
mkdir -p $r/etc/systemd/system/{multi-user.target.wants,graphical.target.wants,bluetooth.target.wants,network-online.target.wants} $r/etc/{sddm.conf.d,sudoers.d,sysusers.d,tmpfiles.d} $r/var/lib/{sddm,shelf}
s=/usr/lib/systemd/system
ln -s $s/graphical.target $r/etc/systemd/system/default.target
ln -s $s/sddm.service $r/etc/systemd/system/display-manager.service
ln -s $s/NetworkManager.service $r/etc/systemd/system/multi-user.target.wants/
ln -s $s/systemd-timesyncd.service $r/etc/systemd/system/multi-user.target.wants/
ln -s $s/bluetooth.service $r/etc/systemd/system/bluetooth.target.wants/
ln -s $s/bluetooth.service $r/etc/systemd/system/dbus-org.bluez.service
ln -s $s/power-profiles-daemon.service $r/etc/systemd/system/graphical.target.wants/
echo shelf > $r/etc/hostname
echo LANG=en_US.UTF-8 > $r/etc/locale.conf
echo 'en_US.UTF-8 UTF-8' > $r/etc/locale.gen
printf '[Autologin]\nUser=guest\nSession=shelf\n' > $r/etc/sddm.conf.d/live.conf
echo 'guest ALL=(ALL:ALL) NOPASSWD: ALL' > $r/etc/sudoers.d/guest; chmod 440 $r/etc/sudoers.d/guest
# guest, password "shelf" (the lock screen asks for one)
printf 'root:x:0:0:root:/root:/usr/bin/bash\nguest:x:1000:1000:Guest:/home/guest:/usr/bin/bash\n' > $r/etc/passwd
printf 'root:!*:14871::::::\nguest:%s:14871::::::\n' "$(openssl passwd -6 shelf)" > $r/etc/shadow
printf 'root:x:0:root\nwheel:x:998:guest\nguest:x:1000:\n' > $r/etc/group
printf 'root:!*::root\nwheel:!*::guest\nguest:!*::\n' > $r/etc/gshadow
mkdir -p $r/home/guest/.local/share/shelf; touch $r/home/guest/.local/share/shelf/setup-assistant.pending
sed -i '/^file_permissions=(/,/^)/d' profiledef.sh
cat >> profiledef.sh <<'P'
file_permissions=(
  ["/etc/shadow"]="0:0:400"
  ["/etc/gshadow"]="0:0:400"
  ["/etc/sudoers.d"]="0:0:750"
  ["/home/guest"]="1000:1000:750"
)
P
# locale-gen runs in the image at the first package step
mkdir -p $r/etc/pacman.d/hooks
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
cd /root
mkarchiso -v -w work -o out profile
mv out/*.iso out/shelf-live.iso
ls -l out
