# Shelf

A private, from-scratch reimplementation of the macOS 27 Golden Gate desktop for Arch Linux.
The full spec is in [`../IDEA.md`](../IDEA.md). Not published, and never distributed with Apple assets.

## Status

| Item | State |
|---|---|
| **M0** nouveau + NVK at 200 Hz, GSP active | scripts ready (`tools/gpu/`), **not run**: needs owner approval + the Arch machine |
| **M0** repo, CI, token generator | done: `design/tokens.json` -> 10 generated outputs, unit-tested |
| **M0** asset importer (SF fonts, cursors) | done: `shelf-assets import/check/symbols`, SHA-256 manifest, unit-tested (no real Apple files yet) |
| **M0** empty Shelf session starts | menu bar runs as a layer-shell surface under KWin 6.8; full login session untested on hardware |
| **M0** packaging | `makepkg` builds all 8 split packages + meta (verified in WSL Arch) |
| **M1** shelf-glass | runs in KWin 6.8.3 (GL ES): blur + saturation, token radii per `shelf-*` surface, 12 px corners on CSD windows, edge lens, Full/Reduced/Off + auto step-down. Edge lens and auto-quality not yet tuned on NVK. |
| **M1** shelf-decoration | runs in KWin 6.8.3: title band, traffic lights (grey when inactive, glyphs on hover), 12 px radius, outline, active/inactive shadows |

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
