#!/bin/bash
# Turns the fresh Arch in the virtual machine into one with CachyOS' repositories and kernel, by CachyOS' own script (their wiki,
# "Adding our repositories to an existing Arch Linux install"). Runs inside, as root:
#   vm.py put NAME tools/dev/vm/cachyos.sh /root/cachyos.sh; vm.py run NAME bash /root/cachyos.sh
set -e
[ "$(systemd-detect-virt)" = kvm ] || { echo "only inside a virtual machine"; exit 1; }
cd /root
curl -fsSO https://mirror.cachyos.org/cachyos-repo.tar.xz
tar xf cachyos-repo.tar.xz
cd cachyos-repo
yes | ./cachyos-repo.sh
pacman -S --noconfirm --needed linux-cachyos cachyos-settings
grub-mkconfig -o /boot/grub/grub.cfg
grep '^\[' /etc/pacman.conf
