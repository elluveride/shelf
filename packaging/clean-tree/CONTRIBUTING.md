# Working on Shelf

Start with the README: build it, then `tools/dev/try.sh build` shows it in a window without installing anything.

## Never submit anything of Apple's

No fonts, icons, SF Symbols, wallpapers, sounds, pointers, logos, screenshots or recordings, not scaled, recoloured or traced either, and no
code from Apple. Not in issues or pull requests either: what was in a git history once stays there. Describe or measure what you see on a
Mac in your own words instead. A new symbol or icon is drawn for Shelf or comes from a collection with a free licence;
[shelfkit/symbols/README.md](shelfkit/symbols/README.md) and [docs/icons.md](docs/icons.md) say how they are made. The test `tools-no_apple`
looks for Apple's files by their content. It doesn't find everything, so passing it proves nothing.

Look at your own screenshots before you attach them: names, networks, files.

## Where things are

| Folder | What |
|---|---|
| `shell/` | menu bar, Dock, Spotlight, Control Center, notifications, widgets |
| `apps/` | the apps, one folder each; `apps/common` is shared |
| `shelfkit/` | what all of them draw with: controls, fonts, icons, symbols |
| `kwin/`, `decoration/` | effects and title bars, plugins inside KWin |
| `session/`, `themes/`, `keyd/` | login, lock screen, services, the Cmd key |
| `portal/` | Open and Save panels and other questions apps may ask the desktop |
| `agent/`, `apps/jarvis/` | the assistant: [docs/jarvis.md](docs/jarvis.md) |
| `design/tokens.json` | sizes, colours, durations and curves |
| `tools/`, `tools/dev/` | commands that are installed, and helpers for testing |
| `packaging/` | Arch packages |

Comments point to `IDEA.md`, `IDEA2.0.md`, `docs/spec-status.md` or `SPEC-...md` now and then. Those are plans and measurements that aren't
in this repository. If a comment makes no sense without them, say so in an issue.

## Style

- Do it the way the file you are in does it. Short code, short comments that say why.
- Sizes, colours and times come from `design/tokens.json`, not from a number in QML or C++. After a change there: `python3 tools/gen-tokens.py --check`.
- Animations use ShelfKit's `MotionAnimation` with a role and a curve; the test `tools-motion` insists on it.
- Texts for people are plain English and say what to do next. No "invalid argument".
- Every control has a name for screen readers. Light and dark both work.
- Decide by what the computer can do, not by its maker or model.
- What may lose data, lock somebody out or send something away is off until somebody turns it on.

## Tests

```sh
tools/dev/safe-ctest.sh build                 # all but one, in a sandbox without your home folder, bus or network
ctest --test-dir build -R '^finder-core$'     # that one: it needs a Trash on a real file system
ctest --test-dir build -R jarvis              # some of them
```

New behaviour comes with a test. A test never touches the real home folder, session, network settings or accounts of whoever runs it.
To see what a change looks like, `tools/dev/kwin-shot.sh build OUT dark-desktop light-spotlight:text` takes pictures in an invisible KWin;
its head lists what it can show.

A change to the glass, the title bars or anything else inside KWin can end a whole session. Try it with `tools/dev/try.sh` first.

## Commits and pull requests

- One finished thing per commit. The first line says what is different for somebody using it, in plain words: "Dock: the menu opens on the
  second display too".
- In the pull request: what you tried, on which graphics card and driver, and what you did not try.
- No keys, passwords, names or addresses in code, tests or messages. Made-up ones are fine.
- No line starting with `Shelf-Source:` in a commit message; a script uses it.

What you send in is merged into the main repository first, where the whole test suite runs again, and comes back here with the next
update. The commit there names you.

## Licence

What you send in is under the licence of the place it goes to: the [GNU General Public License, version 3](LICENSE) for Shelf's own code,
GPL version 2 or later for `kwin/effects/` (the glass is a fork of KWin's blur). [LICENSING.md](LICENSING.md) lists these and the parts from
others. Only send what you wrote yourself or may pass on under that licence, and say where something comes from if it isn't yours.
