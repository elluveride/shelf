# Asset pack

You supply these from your own Mac / Apple downloads. They live only in `~/.local/share/shelf/apple-assets/`
(the pack root, overridable with `$SHELF_ASSETS`) and are never committed.

Put everything in one folder (e.g. `~/apple-assets`) in any layout, then run:

```sh
shelf-assets import ~/apple-assets
shelf-assets check          # what's missing / altered / not converted
shelf-assets symbols        # SF Symbol names the code uses (export these as SVG)
```

| What | How to name / where | Converter needed |
|---|---|---|
| Fonts | Automatic: `shelf-assets fetch-fonts` downloads `SF-Pro`, `SF-Compact`, `SF-Mono`, `NY` .dmg from Apple's CDN (developer.apple.com/fonts) and imports them. Third-party GitHub mirrors are deliberately not used, because the manifest trusts whatever is imported first | `7zip` |
| Cursors | `cursors/<name>.png` at 64×64, optional `cursors/<name>.hotspot` containing `x y`. Names: `default text pointer grab grabbing not-allowed crosshair ew-resize ns-resize nwse-resize nesw-resize copy alias context-menu help zoom-in zoom-out progress`. Beach ball: `cursors/wait-01.png … wait-NN.png` | `xorg-xcursorgen`, `python-pillow` |
| SF Symbols | `symbols/<symbol.name>.svg` exported from the SF Symbols app (Template, Regular weight) | none |
| App icons | `.icns` files: Finder, System Settings, Preview, Terminal, Activity Monitor, App Store, Trash (empty and full), Folder, Apps, … (named as on macOS) | `python-pillow` |
| Wallpapers | `Golden Gate Sunset.heic`, `Golden Gate Night.heic`, `Golden Gate Abstract.heic` | `libheif` |
| Sounds | `Screenshot.aiff`, `Alert.aiff`, `Volume Tick.aiff`, `Notification.aiff`, `Trash.aiff`, `Login.aiff` | `ffmpeg` |
| Logo | `apple-logo.svg` or `.png` (menu bar, boot) | none |

Each file's SHA-256 is recorded in `manifest.toml`. If a re-import finds a changed file with the same name it refuses unless you pass `--replace`.
App icons and symbols also come with the `shelf-icons` and `shelfkit` packages (docs/icons.md), which go before imported ones.

Anything missing falls back to a FOSS placeholder (Inter, JetBrains Mono, Breeze cursors, freedesktop icons).
