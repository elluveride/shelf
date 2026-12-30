# Icons

One resolver, `shelfkit/src/icons.h`, decides what the shell and every Shelf app draw for an app, folder, drive, place
or file. `shelfkit/icons/icon-map.json` first turns desktop ids, `Icon=` names and `StartupWMClass` values into the name of an
icon (`org.kde.dolphin` -> `finder`). For that it tries, in this order:

1. The user's own picture (below).
2. The icon set chosen in Settings, for what it has. Other themes have other names for the same thing: `themeNames` in
   `icon-map.json`, best first, then every id the icon stands for. The themes it inherits from count, but not Breeze, Adwaita and
   hicolor: what a set lacks is Shelf's.
3. Shelf's own art: a PNG of the pack (`<name>.png`, and `<name>-dark.png` for the Dark icon style), a tile (a symbol or a
   logo from `shelfkit/icons/logos/` on a colour) or a folder with a symbol.
4. The app's own icon, fitted to the macOS shape. Square art is masked, a round badge is extended to the edges, and a
   loose logo goes on a background made from its own colours (dark ones in the Dark style).
5. A coloured tile with the app's first letter, when the app has no icon at all.

Where the packages have no pack (built without Apple's files), 3 is Shelf's own set: `shelfkit/icons/own.json` with the drawings in
`own/`, all made for Shelf. A tile there is a symbol or art over the whole tile (824 x 824, no corners or shadow: they come from the
code) on one of twelve colours; a place (folder, Trash, disk) is 1024 x 1024 without a tile. Only names the pack has as well may be in
it, so nothing changes where the pack is (`tools/tests/test_icons.py`). An app of another maker that only the pack knows shows its own icon.
None of them may look like Apple's icon for the same thing.

Documents: `shelfkit/icons/doc-types.json` maps names, extensions and MIME types to a symbol, a colour and a label.
Images, videos and PDFs show a thumbnail; `shelfkit/src/filethumb.h` makes video frames with ffmpeg and PDF pages with
poppler, both optional: without them the document icon stays.

Symbols: `apple-assets/symbols` first, then drawings of Shelf's own in `shelfkit/symbols` (some are Lucide's, see the README.md there). A build
without Apple's files has only those, so every name in use needs one: `tools/tests/test_symbols.py`. After using a new symbol name,
draw it there; a checkout with Apple's files also exports Apple's (`gen-sf-symbols.py`, not in the free source tree).

## The user's choice

Settings > Appearance > Customize Icons… and Icon set. A choice belongs to the icon's name, so two apps that share an icon change
together.

- `~/.local/share/shelf/icons/<name>.fit.png` is fitted to the macOS shape, `<name>.png` ("Use as is") is drawn as it is, in every
  style. `<name>` is in lower case, percent-encoded, a hash when it is too long. `<name>.svg` works too, put there by hand.
  `Icons::setOwn()` writes them; every running program notices the folder and redraws, without looking for anything else again.
- A picture is read by a process of its own (`shelf-settings --read-picture`) with 3 GB of address space, 10 s of processor time and
  15 s in all. PNG and SVG only, by content; at most 32 MB and 40 million points; an SVG that uses other files or multiplies itself is
  refused. What comes back is a plain PNG of at most 1024 px, and only that is kept.
- The icon set is `[Appearance] iconSet` in `shell.conf`, a theme's folder name. Its files are drawn on the image threads with the
  same checks as any app's icon.

## Clear and Tinted

`[Appearance] iconStyle`: `default`, `dark-auto`, `dark-always`, or `clear-` / `tinted-` with `light`, `dark` or `auto`. The style is
read by the resolver, light or dark comes from each program (`ShellSettings.iconMode`). Shelf's icons are flat pictures, so `oneInk()`
takes the art's edge for its background and draws the rest in one ink (design/reference-pack/web/27/SPEC-icon-styles.md). On the
Dock's glass (`AppIcon.glass`) the tile lets it through. Folders, disks, the Trash and documents keep their look. Widgets don't
follow the style.

## Without Apple's files

A checkout without `apple-assets/` builds packages with everything of Shelf's own (`tools/dev/vm/free-packages.sh`):

| | Where it is made | In the packages |
|---|---|---|
| Symbols | `shelfkit/symbols/*.svg` | compiled in |
| Icons | `shelfkit/icons/own.json`, `own/*.svg` | compiled in |
| Mark (menu bar, boot, Setup Assistant, Terminal's greeting) | `shelfkit/symbols/shelf.mark.svg`, `tools/gen-plymouth.py`, `session/fastfetch/disc.txt` | compiled in, plymouth theme, fastfetch |
| Wallpapers, sounds | `tools/placeholders.py --own` | `/usr/share/shelf/own` |
| Account pictures | `data/pictures/*.svg` | `/usr/share/shelf/own/pictures` |
| Pointers | `tools/gen-cursors.py` | `/usr/share/icons/Shelf` |

Whatever `shelf-assets` imported into the home folder comes before them. Tests can point `SHELF_OWN_ART` elsewhere (`shell/backend/ownart.h`).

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

Tests: `shelfkit-icons`, `settings-iconchooser`, `tools/dev/icons-e2e.py` (clicks through it).
