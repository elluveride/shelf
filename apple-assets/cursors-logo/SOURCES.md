# cursors-logo sources

## cursors/ (19 cursors, 64x64 PNG + `<name>.hotspot` "x y" at 64px)

- Source: ful1e5/apple_cursor ("macOS" black variant), release **v2.0.1**
  - https://github.com/ful1e5/apple_cursor
  - https://github.com/ful1e5/apple_cursor/releases/download/v2.0.1/macOS.tar.xz
- License: **GPL-3.0** (repo LICENSE, per GitHub API). It is a fan recreation of Apple's
  macOS cursors; the original designs are Apple's. Private/personal use only here.
- Extraction: parsed the Xcursor files directly (small Python parser), took the nominal-64px
  image(s), un-premultiplied ARGB -> RGBA PNG. Hotspots copied from the Xcursor 64px image header.
  Animated cursors: 40 frames each (upstream frame delay 20 ms).

| Shelf name | Upstream Xcursor | hotspot (64px) |
|---|---|---|
| default | left_ptr | 20 9 |
| text | xterm | 32 34 |
| pointer | hand2 | 22 13 |
| wait (wait-01..40) | wait | 32 32 |
| progress (progress-01..40) | left_ptr_watch | 14 4 |
| grab | openhand | 33 20 |
| grabbing | closedhand | 34 21 |
| not-allowed | crossed_circle | 14 4 |
| crosshair | cross | 31 31 |
| ew-resize | sb_h_double_arrow | 31 31 |
| ns-resize | sb_v_double_arrow | 31 31 |
| nwse-resize | bottom_right_corner | 31 31 |
| nesw-resize | bottom_left_corner | 31 31 |
| copy | copy | 14 4 |
| alias | link | 29 26 |
| context-menu | context-menu | 9 9 |
| help | question_arrow | 31 42 |
| zoom-in | zoom-in | 24 24 |
| zoom-out | zoom-out | 24 24 |

## branding/apple-logo.svg

- Source: Wikimedia Commons, File:Apple_logo_black.svg
  - https://commons.wikimedia.org/wiki/File:Apple_logo_black.svg
  - https://upload.wikimedia.org/wikipedia/commons/f/fa/Apple_logo_black.svg
- License: **Public domain** (simple geometry, not copyrightable) — but **trademarked** by Apple Inc.
- Modification: added `fill="#ffffff"` and a `viewBox="0 0 814 1000"`; transparent background.
