# Icons

One resolver, `shelfkit/src/icons.h`, decides what the shell and every Shelf app draw for an app, folder, drive, place
or file. For a name it tries, in this order:

1. `shelfkit/icons/icon-map.json`: desktop ids, `Icon=` names and `StartupWMClass` values that mean another icon
   (`org.kde.dolphin` -> `finder`).
2. Shelf's own art: a PNG of the pack (`<name>.png`, and `<name>-dark.png` for the Dark icon style), a tile (a symbol or a
   logo from `shelfkit/icons/logos/` on a colour) or a folder with a symbol.
3. The app's own icon, fitted to the macOS shape. Square art is masked, a round badge is extended to the edges, and a
   loose logo goes on a background made from its own colours (dark ones in the Dark style).
4. A coloured tile with the app's first letter, when the app has no icon at all.

Documents: `shelfkit/icons/doc-types.json` maps names, extensions and MIME types to a symbol, a colour and a label.
Images, videos and PDFs show a thumbnail; `shelfkit/src/filethumb.h` makes video frames with ffmpeg and PDF pages with
poppler, both optional: without them the document icon stays.

Symbols: `apple-assets/symbols` first, then Shelf's own drawings in `shelfkit/symbols`. After using a new symbol name,
run `tools/dev/gen-sf-symbols.py` (needs the SF Pro font installed).

## Giving something an icon

- An app: put a 1024 px PNG on the macOS icon grid (body at 100..924) in `apple-assets/icons/pack/<name>.png`, add a line
  to `SOURCES.md` there, and map its ids in `icon-map.json`. `tools/dev/darken-icon.py` draws a dark version.
- A system tool: add a tile to `icon-map.json`.
- A file type: add it to `doc-types.json`.

Then build and run `tools/dev/icon-audit.py`. It lists what is generic, missing, blurry, wrong, Breeze-looking or shared
by two apps, and exits 1 if there is anything; `--sheets DIR` draws contact sheets. `tools/tests/test_icons.py` runs the
same checks on a fixed list of apps (`tools/tests/data/known-apps.json`), all file types, places and symbols.

## How icons reach a PC

`tools/build-icons.py` scales the pack during the build, and the `shelf-icons` package installs the result in
`/usr/share/shelf/icons`. `shelfkit` depends on that package, so nothing has to be imported. Art imported with
`shelf-assets` is used only for icons the package doesn't have.

A running shell notices newly installed apps and icons (`IconWatcher`) and redraws them after about two seconds.

The Clear and Tinted icon styles don't exist in Shelf yet; System Settings shows them disabled.
