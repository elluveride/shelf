# When something goes wrong: the ways back

Nothing here deletes your files. Commands with `sudo` ask for your password. Type them in Terminal, or in a text console if the
desktop is stuck.

| What happened | Go to |
|---|---|
| No menu bar or Dock, but windows still work | [1](#1-the-menu-bar-and-dock-are-gone) |
| The screen is stuck | [2](#2-the-screen-is-stuck-text-console) |
| The new Shelf is worse than the old one | [3](#3-back-to-the-shelf-you-had-before) |
| No glass and plain title bars after an update | [4](#4-after-a-system-update-kwin-or-qt) |
| You want another desktop for now | [5](#5-another-desktop-plasma-or-hyprland) |
| Shelf's settings are a mess | [6](#6-undo-shelfs-settings) |
| The login screen is broken | [7](#7-the-login-screen-is-broken) |
| You want Shelf off the computer | [8](#8-remove-shelf) |
| The graphics driver | [9](#9-back-to-the-proprietary-nvidia-driver) |
| The computer doesn't wake up from sleep | [10](#10-sleep) |

## 1. The menu bar and Dock are gone

Shelf restarts them by itself. After five crashes in a minute it waits half a minute before the next try. To start them right away:

```sh
systemctl --user reset-failed shelf-shell
systemctl --user restart shelf-shell
```

Your open windows stay open. `shelf-record` lists what crashed and when.

## 2. The screen is stuck: text console

1. Press **Ctrl + Super + F3** (Super is the Windows key). A black screen with `login:` appears.
   Ctrl + Alt + F3 only works once you have the current keyboard layout (below). Shelf's older one turns Alt into Cmd, and that
   chord does nothing. If F3 shows a desktop or nothing at all, take F4 or F5: after signing out and in again the desktop itself
   can sit on F3.
2. Type your user name, Return, your password, Return. The password doesn't show while you type.
3. Try section 1 first. If that doesn't help, use section 3, or restart with `systemctl reboot`.
4. **Ctrl + Super + F1** goes back to the desktop.

If the keyboard itself does odd things, press **Backspace + Escape + Return** together. That ends keyd, the program that makes Alt
act as Cmd, until the next restart.

To get the current keyboard layout (PC keyboard):

```sh
sudo cp /usr/share/shelf/keyd/base.conf /etc/keyd/shelf.conf
sudo systemctl restart keyd
```

## 3. Back to the Shelf you had before

```sh
shelf-update --status
shelf-update --rollback
systemctl reboot
```

The first line shows which versions are kept. The second puts the one before the installed one back. It needs no internet and works
from a text console. The same command again brings the newer version back.

`shelf-update` keeps the packages of two versions in `~/.local/share/shelf/packages`, about 140 MB each. It only knows versions that
went through it. If you install packages from a folder, do it like this, and the version you have now stays available:

```sh
shelf-update --keep ~/packages-of-the-installed-version     # refuses a folder with any other version
shelf-update --install ~/packages-of-the-new-version
```

`--install` takes a complete set of one version that was built for the KWin and Qt you have. Anything else it refuses and says
why; adding `--anyway` at the end overrules that, except for damaged packages.

If it says that the previous version was built for another KWin, see section 4: that version would run without glass.

## 4. After a system update (KWin or Qt)

KWin draws the windows, and Shelf's glass, title bars and Mission Control are built for one exact KWin version. When `pacman -Syu`
brings a new one, KWin ignores Shelf's parts until they are rebuilt: plain title bars, no glass. Nothing is lost.

```sh
shelf-update --rebuild
```

This often takes 10 to 30 minutes. Log out and back in afterwards. If you update with `shelf-update` instead of `pacman -Syu`, it
rebuilds by itself.

**If the rebuild fails**, Shelf doesn't fit the new KWin yet. You can keep working without glass, or take the whole system back to
a day before the update. Put that day into the first line:

```sh
DAY=2026/12/20
sed "s|^Include.*|Server = https://archive.archlinux.org/repos/$DAY/\$repo/os/\$arch|" /etc/pacman.conf > ~/pacman-then.conf
sudo pacman --config ~/pacman-then.conf -Syyuu
systemctl reboot
```

This needs internet. Read pacman's list before you say yes: it should be many packages going down together. Don't take KWin back
alone, because Arch doesn't support mixing old and new packages. Then leave updates alone until Shelf has a fix; the next
`pacman -Syu` goes forward again.

## 5. Another desktop: Plasma or Hyprland

Shelf doesn't replace other desktops. On Shelf's login screen, click the power button at the top right and pick another one from the
menu. Other login screens have their own list of sessions.

- **Shelf (Safe Mode)**: Shelf without glass and Genie, and with KWin's own defaults. Start here when Shelf itself doesn't come up.

- **Plasma**: "Plasma (Wayland)" is in the list as soon as KWin and plasma-workspace are installed, but without the package
  `plasma-desktop` it has no panel and no desktop. Install it while everything works, so that it is there when you need it:

  ```sh
  sudo pacman -S --needed plasma-desktop
  ```

- **Hyprland**: `sudo pacman -S --needed hyprland`, then pick "Hyprland" at login. Its settings are its own.

The Cmd keys, once switched on, count in every desktop, because keyd works for the whole computer. (Beside another desktop the
installer leaves them off, and the Setup Assistant asks.) Off, and on again:

```sh
sudo systemctl disable --now keyd
sudo systemctl enable --now keyd
```

## 6. Undo Shelf's settings

Log out, open a text console (section 2), and move what you want to reset out of the way. Moving it back undoes that.

```sh
mv ~/.config/shelf ~/.config/shelf.old                             # Dock, menu bar, widgets, Jarvis settings
mv ~/.config/kglobalshortcutsrc ~/.config/kglobalshortcutsrc.old   # keyboard shortcuts of the desktop
mv ~/.config/kwinrc ~/.config/kwinrc.old                           # window settings
mv ~/.config/kdeglobals ~/.config/kdeglobals.old                   # colours; Shelf sets them again at login
```

Things Shelf only does when you ask have their own way back:

```sh
shelf-app-theme disable                          # Shelf's colours in other apps
shelf-zen uninstall --profile default --apply    # Zen Browser's look
```

Copies from before a change:

- `~/.local/share/shelf/backup/`: files in your home folder (account picture, other apps' colours). The folder appears with the
  first such change.
- `/root/shelf-backup/install/<date>/`: system files that `install.sh` changed. The file `manifest` in it says where each belongs.

`shelf-firstrun` changes none of your settings; it only reports what gets in Shelf's way.

## 7. The login screen is broken

SDDM falls back to a plain screen of its own if Shelf's theme can't load. To choose the plain one yourself:

```sh
sudo mkdir -p /etc/sddm.conf.d
printf '[Theme]\nCurrent=\n' | sudo tee /etc/sddm.conf.d/zz-plain.conf
sudo systemctl restart sddm
```

Delete that file to get Shelf's back. To start Shelf without a login screen, log in on a text console and type `startshelf`.

**Shelf doesn't come up after the password**: you land on the login screen again, and it says so. If the screen stays black, restart
with the power button. Either way sign in again: the next try leaves out what Shelf adds for speed, and the one after that is Safe
Mode. What went wrong is in `~/.local/state/shelf/last-failed-start.txt`; `shelf-gpu-verify` tells whether a graphics driver is there.
[hardware.md](hardware.md) lists what to try for each kind of card.

Shelf starts KWin before the rest of Plasma to save time. To switch that off for good, on a text console, `echo 'export SHELF_EARLY_KWIN=0 KWIN_DISABLE_VULKAN=0' >> ~/.bash_profile` goes back to Plasma's own order at the next login.

**Only the monitors are wrong there** (black, wrong order): Shelf arranges them like your desktop before the login screen appears.
To see what it does, `/usr/lib/shelf/login-displays --print` or `journalctl -b -u sddm | grep login-displays`. To switch it off:

```sh
sudo mkdir -p /etc/sddm.conf.d
printf '[X11]\nDisplayCommand=/usr/share/sddm/scripts/Xsetup\n' | sudo tee /etc/sddm.conf.d/zz-monitors.conf
```

## 8. Remove Shelf

```sh
shelf-uninstall            # shows what it would do, changes nothing
shelf-uninstall --apply    # does it
systemctl reboot
```

It goes by the notes `install.sh` left under `/root/shelf-backup/install/`:

- the login screen you had before comes back (if it can't be switched on, it stops there and nothing else is changed);
- `quiet splash` and the boot splash are taken out of the boot options where Shelf added them, and the boot images are made again;
- keyd, the network services and the other services are as they were before;
- Shelf's packages are removed. Plasma, SDDM and the fonts that came along stay; `~/packages-since-shelf.txt` lists them.

The installer's notes and its copies of your old system files move to `/root/shelf-backup/install-undone-<date>/`.

Your files stay. Shelf's own are in `~/.config/shelf`, `~/.local/share/shelf`, `~/.cache/shelf` and `~/shelf`. The graphics driver was
never changed by the installer, so there is nothing to put back.

**Without the notes** (Shelf was installed by hand), or when `shelf-uninstall` doesn't work: first make sure another desktop works
(section 5). Then:

```sh
sudo plymouth-set-default-theme -R bgrt
sudo pacman -R $(pacman -Qq | grep -E '^shelf(kit$|-)')
sudo systemctl disable --now keyd
sudo rm /etc/keyd/shelf.conf
```

On CachyOS with Limine leave out the `-R` in the first line and run `sudo limine-mkinitcpio` after it.
Use `pacman -R`, not `-Rs` or `-Rns`: those can take KWin, Plasma and the login screen along if they came with Shelf.

**If the installer stopped half-way**: it switches the login screen last, so the computer starts the way it did before. Run it again,
or use `shelf-uninstall` if Shelf's packages are installed already.

## 9. Back to the proprietary NVIDIA driver

Shelf runs with NVIDIA's driver and with nouveau; the installer changes neither. This is only for those who switched with
`shelf-gpu-switch` themselves.

`shelf-gpu-switch --apply` saved every file it touched under `/root/shelf-backup/nvidia/<date>/`. See which dates there are, then
roll back:

```sh
sudo ls /root/shelf-backup/nvidia
sudo shelf-gpu-switch --rollback /root/shelf-backup/nvidia/<date>
systemctl reboot
```

It restores the files, installs the packages it had removed (`nvidia-open-dkms` and `nvidia-utils` in older backups) from pacman's
cache and rebuilds the boot image. If the cache no longer has them, it says so; then run `sudo pacman -S nvidia-open-dkms nvidia-utils` and `sudo mkinitcpio -P` before the restart.

It only knows Limine with mkinitcpio and stops before the first change on anything else. With another boot loader (rEFInd,
systemd-boot, GRUB, CachyOS' Limine), look through the kernel options for `nouveau` and `nvidia` yourself.

**If you can't boot to a desktop:** add `nouveau.modeset=0` to the kernel options for one start, log in on the text console, and run
the commands above. In rEFInd, select the entry and press F2, then F2 again on the first line to edit it. In Limine, press `e`.

## 10. Sleep

If the screens stay black and no key helps, hold the power button for five seconds; what wasn't saved is lost. After the start,
`shelf-sleep-check` says what the journal knows about it. Don't use Sleep again before you have read [sleep.md](sleep.md), which has
a setting against a hang that one computer had, and a test.

To take back what sleep.md had you set:

```sh
sudo rm -f /etc/systemd/sleep.conf.d/50-shelf-sleep.conf
sudo rm -f /etc/udev/rules.d/90-shelf-wakeup.rules
```

The first counts from the next sleep, the second after a restart.
