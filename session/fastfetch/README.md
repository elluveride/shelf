# Shelf terminal: fastfetch + fish

Every new interactive fish shell in a Shelf session prints a fastfetch block: a solid white Apple logo
(`apple.txt`, 10 lines of sextant block characters, 2×3 sub-cells each, traced from the Apple logo outline) next to exactly 10 info lines:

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

## Keeping the logo and the stats the same height

The logo and the stats must have the same number of lines. Every module prints exactly one line:
`display.showErrors` prints a line even when detection fails (for example, a VM has no DMI board).
The GPU module hides integrated GPUs, and Disk shows only `/`. If you add or remove a module, redraw
`apple.txt` at the new height: trace the logo onto a 2×3 sextant grid (3 pixel rows per text line, U+1FB00 block; Shelf Terminal's generated block font draws them seamlessly), and remember
that a terminal cell is about twice as tall as it is wide.
