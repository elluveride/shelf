# The font

Settings > Appearance > Font and Fixed-width font. Two keys in `~/.config/shelf/shell.conf`, `[Appearance] font` and
`fontFixed`, each a family's name. No key means Apple's, SF Pro and SF Mono, and then everything is drawn as if there were no
choice at all.

**Where Apple's fonts aren't installed**, Inter and JetBrains Mono stand in for them everywhere, the lock and login screens included, and the
pop-up says "Inter (Default)". They come from Arch's packages. Shelf neither brings nor downloads Apple's fonts. Where this page says SF Pro,
read Inter then.

## Who reads it

One reader, `shelfkit/src/uifont.h` (`ShelfKit::UiFont`). It watches the file, so an open program changes at once.

| Where | How |
| --- | --- |
| Shell and QML apps | `Tokens.qml` takes its families from it; every role (`Tokens.bodyFont`, ...) follows |
| TextEdit, Preview, Archive Utility, Terminal, Activity Monitor | `shelfui::uiFont()`; `followFont()` gives open widgets the new font |
| Terminal and TextEdit's plain text | the fixed-width font, unless a Terminal profile names its own |
| Window titles | `decoration/` (inside KWin) |
| Lock screen and screen saver | read the key when they start |
| Other apps | `shelf-app-theme font`, started by the shell at each change |

`shelf-app-theme font` writes `fontconfig/conf.d/55-shelf-font.conf` (what `sans-serif`, `system-ui`, `monospace` and the like
mean), the fonts in `kdeglobals` (running KDE apps follow), and GTK's `gtk-font-name` with GNOME's two settings (running GTK apps
follow). Every change is written down first and taken back with the default; what was changed elsewhere since then stays. Programs
that ask fontconfig only once show the font when they are opened again.

## What stays Apple's

- Symbols are drawings, not letters (`SFSymbol`). The logo in the menu bar and the keys in menus use `Tokens.symbolFont`.
- Letters on icons: the extension on a document, the first letter of an app without an icon. They belong to the art.
- Text that is part of a document: Preview's text notes, a rich text's Helvetica.
- Letters the chosen font lacks come from SF Pro.

Letter spacing in `design/tokens.json` was measured for SF Pro. `Tokens.tracked()` and `UiFont::tracking()` give 0 for any other font,
Inter in its place included.

## What can't follow

- **The login screen.** It runs as the user `sddm` before anybody is logged in: it can't read a home folder, neither the setting nor
  a font installed there, and its own settings belong to root. It keeps SF Pro. By hand, for a font under `/usr/share/fonts`:
  add `font=<family>` below `[General]` in `/usr/share/sddm/themes/shelf/theme.conf.user`.
- **The start-up screen** (Plymouth) is a picture made before any of this exists.
- **Zen's own bars** name SF Pro in `session/zen/userChrome.css`, Music's page in `session/music/userContent.css`.
- **Flatpak apps** get GTK's font name through the portal, but their own fontconfig.

Tests: `shelfkit-uifont`, `tools/tests/test_app_theme.py`, `tools/dev/fonts-e2e.py` (clicks through it), and `tools/dev/long-names.py`
with `LONGNAMES_FONT=<family>`.
