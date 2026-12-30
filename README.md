# Shelf

A private, from-scratch reimplementation of the macOS 27 Golden Gate desktop for Arch Linux.
The spec is [docs/IDEA2.0.md](docs/IDEA2.0.md). Not published yet; a free release is planned from a clean repository, never with Apple assets (spec, 10.1).

## Licence

GPL version 3, with the KWin effects under GPL-2.0-or-later. Not covered: Apple's files, which nobody may pass on: [LICENSING.md](LICENSING.md).

## Status

What is done, partly done, missing or waiting for the owner, for every requirement of the spec and with the evidence:
[docs/spec-status.md](docs/spec-status.md).

## Layout

See section 9.1 of the spec. **Apple-owned files (`apple-assets/`, `design/reference-pack/`) are tracked at the moment**, so this repository must stay private;
the spec (4.1) wants them out of git.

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

On an installed, booted Arch Linux or CachyOS (archinstall "minimal" is enough), logged in as your normal user, online:

```sh
# copy this folder to the machine (put the asset pack next to it as ./apple-assets if you have it), then:
bash install.sh
```

It asks for your sudo password once and then runs unattended: system update, what the
graphics card still lacks (the driver you have stays, NVIDIA's own too: [docs/hardware.md](docs/hardware.md)), builds and installs all Shelf packages, imports the asset pack and SF fonts,
NetworkManager / SDDM / keyd / Flatpak, boot splash, then reboots. Other desktops and their login screen stay. It never touches disks; every system file it
edits is backed up under `/root/shelf-backup/install/`. If a step fails, fix it and re-run; finished steps are skipped.
`shelf-uninstall` takes it all back.
Options are listed at the top of `install.sh` (`SHELF_KEYD=mac`, `SHELF_SKIP_PLYMOUTH=1`, ...).

On the first login the **Setup Assistant** opens for customisation. Afterwards keep it current with `shelf-update`.

Manual route: `packaging/arch/build-all.sh`,
`shelf-assets import ~/apple-assets && shelf-assets check`, then pick **Shelf** at the login screen.

Rollback: [docs/rollback.md](docs/rollback.md). Asset pack: [docs/asset-pack.md](docs/asset-pack.md).
