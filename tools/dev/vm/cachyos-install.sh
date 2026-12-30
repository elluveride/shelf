#!/bin/bash
# A CachyOS as its own installer makes it (Plasma, fish, btrfs), on the machine's second disk, unattended. Runs inside, as root, in a fresh Arch:
#   vm.py new host; vm.py start host --second; vm.py put host tools/dev/vm/cachyos-install.sh /root/
#   vm.py run host bash /root/cachyos-install.sh limine      (or systemd-boot, grub, refind)
#   vm.py freeze host cachyos-limine --second
# Not covered: the graphical installer and the live system it runs in.
set -e
[ "$(systemd-detect-virt)" = kvm ] && [ -b /dev/vdb ] || { echo "only inside a virtual machine with a second disk"; exit 1; }
cd /root
if ! pacman -Qq cachyos-cli-installer-new >/dev/null 2>&1; then
  curl -fsSO https://mirror.cachyos.org/cachyos-repo.tar.xz
  tar xf cachyos-repo.tar.xz
  ( cd cachyos-repo && yes | ./cachyos-repo.sh )
  pacman -S --noconfirm --needed cachyos-cli-installer-new arch-install-scripts gptfdisk parted dosfstools btrfs-progs efibootmgr rsync
fi
# December 2026: the installer asks for a package that has another name in the repositories by now
grep -q btrfs-assistant /usr/bin/pacstrap || sed -i '1a set -- "${@/#btrfs-assistant-git/btrfs-assistant}"' /usr/bin/pacstrap
cat > after.sh <<'A'
#!/bin/bash
# what the test rig needs in it: the agent it talks to, and one kernel message line on the serial port
arch-chroot "$1" pacman -S --noconfirm --needed qemu-guest-agent
A
chmod +x after.sh
cat > settings.json <<J
{ "install_type": "simple", "headless_mode": true, "device": "/dev/vdb", "fs_name": "btrfs", "subvolumes": "default",
  "partitions": [ {"name": "/dev/vdb1", "mountpoint": "/boot", "size": "2G", "fs_name": "vfat", "type": "boot"},
                  {"name": "/dev/vdb2", "mountpoint": "/", "size": "100%", "type": "root"} ],
  "hostname": "cachyos", "timezone": "Europe/Berlin", "user_name": "tester", "user_pass": "tester", "root_pass": "tester",
  "user_shell": "/usr/bin/fish", "desktop": "kde", "bootloader": "$1", "post_install": "/root/after.sh" }
J
cachyos-installer --config settings.json
