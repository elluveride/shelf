# Zen Browser in Shelf

Makes Zen Browser look native in Shelf's macOS 27 "Golden Gate" session: Golden Gate traffic lights at the top left
of Zen's sidebar, no title bar, SF Pro as the UI font, and Light/Dark following Shelf's appearance.

| File | Goes to | What it does |
|---|---|---|
| `userChrome.css` | `<profile>/chrome/shelf-zen.css` (+ one `@import` line in `chrome/userChrome.css`) | traffic lights, window hairline, UI font, top-row geometry |
| `user.js` | a marked block in `<profile>/user.js` | enables userChrome.css, client-side decorations, lights on the left, follow the system scheme, overlay scrollbars, global menu |

Nothing is installed into a profile automatically. `shelf-zen` (tools/shelf_zen.py) is opt-in and dry-run by default.

## Install (on the Arch machine)

The Shelf package installs these files to `/usr/share/shelf/zen/` and the `shelf-zen` command to `/usr/bin`.

```sh
shelf-zen profiles                                   # list Zen profiles; [default] = the one Zen opens
shelf-zen install --profile default                  # dry run: prints exactly what would change
# quit Zen completely, then:
shelf-zen install --profile default --apply
```

`--profile` takes `default`, a profile name from `shelf-zen profiles`, or a profile directory
(`~/.zen/<id>.Default (release)` for older Zen releases, `~/.config/zen/...` for newer ones, Flatpak under
`~/.var/app/app.zen_browser.zen/.zen/`). `default` is the profile in profiles.ini's `[Install…]` section, which is
the one Zen really opens; a `Default=1` line on another profile (Zen's Flatpak leaves one on an empty
"Default Profile") is ignored when an `[Install…]` section exists. Nothing shows up in Zen until `--apply` has run
against that profile and Zen has been restarted.

`user.js` sets `zen.view.window.scheme` to 2 (follow the system) on every start, which replaces a Dark/Light choice
made in Zen's settings.

What `--apply` does:
- writes `chrome/shelf-zen.css` (a copy of `userChrome.css`);
- adds one line, `@import "shelf-zen.css";`, at the top of your existing `chrome/userChrome.css`
  (or creates the file). Your own rules stay where they are;
- adds or replaces a `// >>> shelf-zen` ... `// <<< shelf-zen` block in `user.js`; everything outside it is untouched.

Every file it changes or deletes is first copied to `<file>.shelf-bak-<timestamp>`. Running it again changes nothing.

Undo: `shelf-zen uninstall --profile "Default (release)" --apply` (also dry run without `--apply`). Zen keeps the
prefs from the removed block in `prefs.js`; reset them in `about:config` if you want Zen's defaults back
(mainly `browser.tabs.inTitlebar`, `zen.view.experimental-force-window-controls-left`).

Fonts: run `shelf-assets fetch-fonts` once so "SF Pro Text" is installed; otherwise the UI falls back to the
system font.

## Why client-side decorations (CSD) and not Shelf's title bar

Shelf's KWin decoration draws Golden Gate title bars for server-side-decorated windows. With
`browser.tabs.inTitlebar = 0`, Zen gets that decoration, but then it has a title bar with the window title
*above* its own sidebar and toolbar: two stacked bars, which is not how Zen looks on a Mac.

On macOS, Zen hides the title bar and puts the window controls in the top row of its sidebar, next to
back/forward/reload, so the page gets the full window height. Zen's CSD mode on Linux uses the same layout with
GTK-drawn buttons. `userChrome.css` restyles those buttons as Golden Gate lights:

- 14 pt discs at a 23 pt pitch, close / minimize / zoom from left to right regardless of GTK's button layout.
- The top row is a 52 pt toolbar band (Golden Gate unified-toolbar geometry): the first light is centred at
  (26, 26) pt from the window's outer corner, as in Finder, Safari, System Settings and Shelf's own toolbar
  windows. Back/forward share the lights' centre line. For a compact 32 pt band, put
  `:root { --shelf-toolbar-band: 32px !important; --shelf-light-first-center: 16px !important; }` after the
  import in your `userChrome.css`.
- Glass look from `design/tokens.json` `color.trafficGlass` (SPEC-window-chrome.md section 2): a vertical
  top/mid/bottom body gradient, a side rim and coloured glow in light mode, bright 1 pt top/bottom arcs in dark
  mode. Background windows get neutral grey lights. Hovering the group shows all three glyphs (×, −, and the
  Golden Gate zoom triangles), and the light under the pointer grows 1.18×.
- The window hairline: black 0.22 in light mode; black 0.93 plus a 1 pt white 0.09 inner line in dark mode.
  Shelf's compositor clips CSD windows to the 15 pt window radius and draws the shadow.

`tools/tests/test_shelf_zen.py` checks that the stylesheet's sizes and colours match `design/tokens.json`, so
re-run the tests after changing the chrome tokens.

## Dark / Light

Shelf sets `org.gnome.desktop.interface color-scheme` when you switch appearance, and the XDG portal serves it as
`org.freedesktop.appearance color-scheme`. Zen reads it through the portal: `zen.view.window.scheme = 2`
(automatic) makes the browser chrome follow it, and `layout.css.prefers-color-scheme.content-override = 2` makes
web pages' `prefers-color-scheme` follow it too. This needs `xdg-desktop-portal` with a backend that provides
the Settings interface (xdg-desktop-portal-gtk was used in testing).

## What doesn't integrate

- **Global menu**: the `widget.gtk.global-menu.*` prefs make Firefox export its menu bar over DBusMenu (KDE
  appmenu protocol). In the Shelf test session, Zen's File/Edit/View/Spaces/History/Bookmarks/Tools/Help titles
  showed in Shelf's menu bar once `libdbusmenu-gtk3` was installed, and the stylesheet then hides Zen's "..."
  button as Zen does on macOS. Firefox calls this experimental on Wayland, so some menus may fill in late.
  Without `libdbusmenu-gtk3` the menu bar only shows the app name and Zen keeps its own "..." menu button.
  Install it with `pacman -S libdbusmenu-gtk3`.
- **Traffic-light behaviour**: zoom is plain maximize/restore. There's no Golden Gate window-management menu and
  no tiling popover on hover, because the lights are Zen's GTK buttons restyled with CSS.
- **Shadow and corners** come from Shelf's compositor (KWin + shelf-glass), not from Zen. On another desktop the
  window would have square corners and no shadow.
- **Fonts in web pages** stay whatever sites and fontconfig choose; only the browser UI uses SF Pro.
- **Zen updates** can rename the elements the stylesheet targets (`.titlebar-buttonbox-container`,
  `#zen-sidebar-top-buttons`). Tested with Zen 1.25b. If the lights look wrong after an update, uninstall.
  The stylesheet only restyles; it never hides Zen's window controls.
- Compact mode and the right-side sidebar keep Zen's own layout (the 52 pt band only applies to the normal
  sidebar).

## See-through Zen

With a transparency mod (Transparent Zen) the window is see-through, but no Firefox asks for blur on Linux. shelf-glass therefore puts
its glass behind the apps listed as `BlurBehind` in kwinrc, `[Effect-shelf-glass]`: `app.zen_browser.zen,zen` by default. Only where the
window really is see-through, and only behind its main windows. Test: `tools/dev/see-through.sh`.
