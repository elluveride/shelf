# Shelf

A private, from-scratch reimplementation of the macOS 27 Golden Gate desktop for Arch Linux.
The full spec is in [`../IDEA.md`](../IDEA.md). Not published, and never distributed with Apple assets.

## Status: M0 (Foundation and GPU)

| M0 gate item | State |
|---|---|
| nouveau + NVK at 200 Hz, GSP active | scripts ready (`tools/gpu/`), **not run**: needs owner approval + the Arch machine |
| repo, CI, token generator | done: `design/tokens.json` → 10 generated outputs, unit-tested |
| asset importer (SF fonts, cursors) | done: `shelf-assets import/check/symbols`, SHA-256 manifest, unit-tested |
| empty Shelf session starts, Hyprland still works | session files + placeholder menu bar written; untested on hardware |

## Layout

See IDEA.md 9.1. Apple-owned files (`design/reference-pack/`, the asset pack) are gitignored, and CI fails if one is committed.

## Develop

```sh
python tools/gen-tokens.py            # -> build/generated/
python -m unittest discover -s tools/tests
cmake -S . -B build -G Ninja && cmake --build build
# nested compositor, so a crash never kills your session:
kwin_wayland --windowed --socket shelf-dev &
WAYLAND_DISPLAY=shelf-dev build/bin/shelf-shell
```

## Install (owner's machine)

1. GPU switch: `sudo tools/gpu/shelf-gpu-switch` (dry run) → review → `--apply` → reboot → `shelf-gpu-verify`.
2. `packaging/arch/build-all.sh`
3. `shelf-assets import ~/apple-assets && shelf-assets check`
4. Log out and pick **Shelf** at the login screen.

Rollback: [docs/rollback.md](docs/rollback.md). Asset pack: [docs/asset-pack.md](docs/asset-pack.md).
