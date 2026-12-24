# Shelf

A private, from-scratch reimplementation of the macOS 27 Golden Gate desktop for Arch Linux.
The full spec is in [`../IDEA.md`](../IDEA.md). Not published, and never distributed with Apple assets.

## Status

Milestones are IDEA.md section 10. "Done" means built, tested in CTest or the nested KWin harness, and seen on the
owner's Arch machine; no milestone gate has been formally signed off by the owner yet.

| Milestone | State |
|---|---|
| **M0** Foundation and GPU | Done. Owner's RTX 3060 runs nouveau + NVK (KWin composites through Zink on NVK, DP-1 at 200 Hz); `tools/gpu/` scripts. `design/tokens.json` -> `tools/gen-tokens.py` (QML, C++, kwinrc, Mission Control, Zen CSS), unit-tested. `shelf-assets` imports fonts, cursors, icons, wallpapers, symbols. The Shelf session logs in on real hardware (SDDM, own LnF splash). Hyprland side-by-side: not re-checked. |
| **M1** Core shell | Done. ShelfKit; shelf-glass (blur, saturation, token radii, tiled Control Center glass, edge lens, Full/Reduced/Off auto quality with back-off; publishes its level on D-Bus so the shell falls back to opaque fills); shelf-decoration (Golden Gate traffic lights with macOS hit cells, outline, shadows); menu bar with global menu (DBusMenu/appmenu) and fallback menus; Dock (pins, magnification, drag reorder, Stacks, Trash, context menus); notification server + banners; keyd Cmd layer. Open: glass costs 1.9-4.6 ms/frame on NVK, over the 1.5 ms budget, so it runs at Reduced there. |
| **M2** Polish and system UI | Implemented, being calibrated against the reference pack: Spotlight (apps, files, actions, clipboard, calculator), Control Center + edit mode, Notification Center + widgets (desktop and NC, editing gallery), volume/brightness HUDs, screenshots (Cmd+Shift+3/4/5 + Screenshot app), login (SDDM theme), lock screen (kscreenlocker theme, PAM verified), Plymouth theme. Owner's side-by-side eye test still running (`tools/dev/compare.py`). |
| **M3** Spaces and motion | Mostly done: Mission Control + App Exposé + Spaces bar (KWin QML effect with 1:1 swipe handlers), Cmd+Tab switcher (quit/hide), Apps view, window open/close scale, Genie minimise. Not done: fullscreen Spaces; gestures untested on a touchpad (owner's box has none). |
| **M4** Finder and Settings | Mostly done: Finder (icon/list/column/gallery, sidebar, tabs, Get Info, Go to Folder, Quick Look), System Settings app (Appearance, Wallpaper, Desktop & Dock, Displays via kscreen-doctor, Lock Screen, Menu Bar, ...; several panes are still placeholders), Terminal (Konsole KPart). Not done: Open/Save portal; some KDE dialogs are still reachable. |
| **M5** Jarvis and apps | In progress: Preview, Activity Monitor, Calculator done. shelf-agent (Jarvis) and the App Store are being built on their own branches; Spotlight only shows an "Ask Jarvis" row so far. |
| **M6** Dogfood to 1.0 | In progress: `install.sh` (unattended), Setup Assistant (first login), split Arch packages, a pacman hook that flags KWin upgrades (`shelf-update` rebuilds), QEMU install harness (`tools/vm/`), rollback (`shelf-update --rollback`, `docs/rollback.md`), budgets (`tools/dev/budgets.sh`), days without a crash (`shelf-record`). Open: the 14 days. |

## Layout

See IDEA.md 9.1. Apple-owned files (`design/reference-pack/`, the asset pack) are gitignored, and CI fails if one is committed.

## Develop

```sh
python tools/gen-tokens.py                       # -> build/generated/
python -m unittest discover -s tools/tests
cmake -S . -B build -G Ninja -DSHELF_BUILD_KWIN=ON && cmake --build build
build/bin/shelf-shell --windowed --demo --grab /tmp/g    # render surfaces to PNG, no compositor needed
tools/dev/kwin-test.sh build /tmp/kt                     # headless KWin + both plugins + shell -> /tmp/kt/workspace.png
```

`kwin-test.sh` runs `kwin_wayland --virtual` with an isolated config and install prefix, then captures the
composited frame over D-Bus (ScreenShot2). It works on the real machine and in WSL2. WSL2 has no DRM device,
so the script loads `vgem`, which gives Mesa a render node; KWin then composites with GL ES on the host GPU via d3d12.

## Install

On an installed, booted Arch Linux (archinstall "minimal" is enough), logged in as your normal user, online:

```sh
# copy this folder to the machine (put the asset pack next to it as ./apple-assets if you have it), then:
bash install.sh
```

It asks for your sudo password once and then runs unattended: system update, drivers for the detected GPU
(NVIDIA gets nouveau + NVK), builds and installs all Shelf packages, imports the asset pack and SF fonts,
NetworkManager / SDDM / keyd / Flatpak, boot splash, then reboots. It never touches disks; every system file it
edits is backed up under `/root/shelf-backup/install/`. If a step fails, fix it and re-run; finished steps are skipped.
Options are listed at the top of `install.sh` (`SHELF_KEYD=mac`, `SHELF_SKIP_PLYMOUTH=1`, ...).

On the first login the **Setup Assistant** opens for customisation. Afterwards keep it current with `shelf-update`.

Manual route: GPU switch `sudo tools/gpu/shelf-gpu-switch` (dry run, then `--apply`), `packaging/arch/build-all.sh`,
`shelf-assets import ~/apple-assets && shelf-assets check`, then pick **Shelf** at the login screen.

Rollback: [docs/rollback.md](docs/rollback.md). Asset pack: [docs/asset-pack.md](docs/asset-pack.md).
