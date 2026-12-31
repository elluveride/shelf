# Wallpaper Engine

Settings > Wallpaper lists the wallpapers of [Wallpaper Engine](https://store.steampowered.com/app/431960) that Steam has on this
computer (its own, the user's and the Workshop's; packaged, Flatpak and Snap Steam, and libraries on other disks). Scenes, videos and web
pages play; wallpapers that are Windows programs don't.

Needs Wallpaper Engine in Steam and the player [linux-wallpaperengine](https://github.com/Almamu/linux-wallpaperengine)
(GPL-3.0, AUR: `linux-wallpaperengine-git`). Shelf ships neither.

- `shelfkit/src/enginewallpapers.*` finds them. `ShellSettings.wallpaper` is `wpe-<folder>`.
- `shell/backend/livewallpaper.*` runs one player for all displays, as a layer surface on the background layer. When its first frame
  is there, Main.qml makes the desktops anew, see-through and on the bottom layer. Three failed starts and it stays with the picture;
  Settings shows the player's last line. Never in Safe Mode.
- The still in `~/.cache/shelf/wallpaper-engine/` is the player's own first frame. The lock screen, Mission Control, the menu bar's
  colours and the widgets use it: they don't move.
- KWin sends no frame callbacks to a covered surface, so the player rests under a full-screen window. Not measured on a real card.
