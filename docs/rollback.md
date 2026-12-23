# Rollback

## GPU: back to the proprietary NVIDIA driver

`shelf-gpu-switch --apply` saved every file it touched under `/root/shelf-backup/nvidia/<timestamp>/`
(the `manifest` there maps original path → saved copy), and the removed packages stay in the pacman cache.

```sh
sudo shelf-gpu-switch --rollback /root/shelf-backup/nvidia/<timestamp>
sudo reboot
```

The rollback script restores files, reinstalls `nvidia-open-dkms`/`nvidia-utils` from `/var/cache/pacman/pkg`, and runs `mkinitcpio -P`.
**If you can't boot to a desktop:** pick the previous kernel entry in Limine, or press `e` on the entry and append
`nouveau.modeset=0`, then log into a TTY and run the command above.

Manual equivalent:
1. `cp -a` each file listed in `manifest` back to its original path (includes `limine.conf` and `/lib/firmware/edid/gf240a.bin`).
2. `pacman -U /var/cache/pacman/pkg/nvidia-open-dkms-*.pkg.tar.zst /var/cache/pacman/pkg/nvidia-utils-*.pkg.tar.zst`
3. `mkinitcpio -P` and reboot.

## Shelf session

Shelf is additive. To remove it: `pacman -Rns shelf-desktop shelfkit shelf-icons shelf-shell shelf-session shelf-themes shelf-tools shelf-keyd`.
Plasma and Hyprland sessions never depend on it. Config files Shelf changed are backed up first in
`~/.local/share/shelf/backup/<timestamp>/`. Copy them back to restore.

keyd is system-wide (it applies to every session). Disable it with `sudo systemctl disable --now keyd`, or remove `/etc/keyd/shelf.conf`.
