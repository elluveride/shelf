# Shelf terminal: fastfetch + fish

Every new interactive fish shell in a Shelf session prints a fastfetch block: a solid white Apple logo next to
exactly 10 info lines. Inside Shelf Terminal the logo is an image: the asset pack's `apple-logo.svg` rendered
white on transparent to a PNG exactly as tall as the info block (see "Image logo" below). Everywhere else it is
`apple.txt`, 10 lines of sextant block characters (2×3 sub-cells each):

```
user@host
─────────
● OS / ● Kernel / ● Uptime / ● CPU / ● GPU / ● Mobo / ● RAM / ● Disk
```

## Files

| Source | Installed to |
| --- | --- |
| `fastfetch/config.jsonc` | `/usr/share/shelf/fastfetch/config.jsonc` |
| `fastfetch/apple.txt` | `/usr/share/shelf/fastfetch/apple.txt` |
| `fish/shelf.fish` | `/usr/share/fish/vendor_conf.d/shelf.fish` |

## Behaviour

- Runs only in interactive shells attached to a terminal (`status is-interactive`, `isatty stdout`). It never
  runs for `fish -c`, scripts, or `TERM=dumb`.
- Runs only inside Shelf: `SHELF_TERMINAL=1` (Shelf's Terminal app), `XDG_CURRENT_DESKTOP` containing
  `Shelf`, or `SHELF_SESSION=1` together with `XDG_SESSION_DESKTOP=shelf` (what `startshelf` exports).
  Shells in Hyprland (`HYPRLAND_INSTANCE_SIGNATURE`) and plain Plasma never run it.
- Calls `fastfetch -c <share>/shelf/fastfetch/config.jsonc --logo <share>/shelf/fastfetch/apple.txt`. The
  paths come from the snippet's own location, so a `/usr/local` prefix works too.
- Also turns off the fish greeting and sets a prompt (`user@host  ~/dir  branch  ›`, a red exit code on
  failure, and the duration on the right for commands that take 2 s or more). Each of these is skipped
  if you have your own `fish_greeting.fish`, `fish_prompt.fish` or `fish_right_prompt.fish` in
  `~/.config/fish/functions`. Anything in your `config.fish` or `conf.d` also wins, because fish reads
  vendor snippets first.
- To opt out, export `SHELF_NO_FASTFETCH=1` in the environment, for example in
  `~/.config/environment.d/`. Setting it in `config.fish` is too late: vendor snippets run first.

## Image logo (Shelf Terminal)

Shelf Terminal hosts Konsole's terminal part, which draws inline images (iTerm2 OSC 1337, sixel, kitty `t=d`).
When `TERM_PROGRAM=Shelf_Terminal` the snippet switches to fastfetch's `iterm` logo type:

- Source: `$XDG_DATA_HOME/shelf/apple-assets/cursors-logo/branding/apple-logo.svg` (or `raw/branding/` as
  `shelf-assets import` stores it). It is Apple content: it lives only in the private asset pack, never in git.
- Cache: `$XDG_CACHE_HOME/shelf/fastfetch/apple-logo-<W>x<H>x10-<fill>.png` + `.cols`. `rsvg-convert` renders it
  with every fill forced to white (`SHELF_TERM_LOGO_COLOR`: the Light profile exports its text colour instead, as a
  white logo would vanish on Terminal's white background; the block-art fallback follows it too), 10 × H px tall (H = cell height from `SHELF_TERM_CELL`, which the terminal's
  profile exports), width by the SVG's aspect ratio, on a transparent canvas of exactly `cols` × 10 cells so
  Konsole draws it 1:1. It is re-rendered only when the SVG is newer than the PNG (or the cell size changes).
- fastfetch gets `--logo-type iterm --logo-width <cols> --logo-height 10 --logo-padding-left 2
  --logo-padding-right 2`.
- Missing SVG, `rsvg-convert` or `SHELF_TERM_CELL`, or any other terminal: the `apple.txt` block art.

Why not `kitty-direct`: it passes a file path (`t=f`), which Konsole doesn't implement (only `t=d`). `iterm`
needs no ImageMagick and sends the PNG as-is.

Why Konsole's part rather than patching qtermwidget: konsolepart already implements all three image protocols,
is maintained upstream, and is an ordinary in-process QWidget, so it works under Wayland and keeps Terminal's look
(Shelf writes its own profile + colour scheme to `~/.cache/shelf/terminal` and loads it by absolute path; the
owner's own Konsole profiles and `konsolerc` are never read or written). Konsole sizes images in logical pixels,
so on a scaled (HiDPI) output the logo is upscaled like any bitmap; at 100 % it is drawn 1:1.

## Keeping the logo and the stats the same height

The logo and the stats must have the same number of lines. Every module prints exactly one line:
`display.showErrors` prints a line even when detection fails (for example, a VM has no DMI board).
The GPU module hides integrated GPUs, and Disk shows only `/`. If you add or remove a module, change `lines` and
`--logo-height` in `fish/shelf.fish` and redraw `apple.txt` at the new height: use a 2×3 sextant grid (3 pixel rows per text line, U+1FB00 block; Konsole draws these cells itself, seamlessly), and remember
that a terminal cell is about twice as tall as it is wide.
