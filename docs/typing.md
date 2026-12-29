# Typing in Shelf's apps

IDEA2.0.md 12.3 "Text and typing". One engine, `shelfkit/typing`, knows no toolkit; two thin sides put it into every app:

| Side | Used by | Installed by |
|---|---|---|
| `shelfkit/src/quicktyping.cpp` | QML fields: Settings, Finder, Spotlight, Jarvis, the shell's panels | `registerImageProviders()` |
| `apps/common/widgets/widgettyping.cpp` | TextEdit, Preview, Archive Utility, Activity Monitor, Terminal's own fields | `installWidgetAccess()` |

A new field needs nothing. `property bool spellCheck: false` leaves the underlines out of a multi-line field; `smartText: true` asks
for quotes, dashes and capitals.

- **Accents.** They come with the first key repeat, so after Settings > Keyboard > Delay until repeat, or after 500 ms when keys
  don't repeat. Number keys, arrows with Return or Space, a click; Escape closes the popover only. Not in password fields, not in
  Terminal's text. A letter without accents repeats.
- **Spelling.** Hunspell in a thread of its own, only for the paragraphs in sight, 250 ms after the last key. The word being typed
  isn't judged. What it finds is painted over the text and is never part of the document. Not checked: capitals only, words with
  digits, addresses, paths, other scripts. The language is that of the system; without a dictionary nothing is underlined.
  Learned words: `~/.local/share/shelf/spelling/words.txt`, one per line. Ignore Spelling lasts until the document closes.
- **Quotes, dashes, capitals.** TextEdit only: rich text, and plain text that is unnamed or called .txt/.text (not CMakeLists.txt,
  requirements.txt and the like, nor text starting with `#!` or `<?`). Not in Latin-1 files, which have no curly quotes. Each is a
  step of its own for Undo.
- **Write with Jarvis.** Last in a field's right-click menu when text is selected; never of a password. The panel's Replace comes back over
  `org.shelf.Field` (`textbridge.h`): only the shell is heard, only with the id of the last text sent, only while the field is in sight, can be
  written in and its whole text is the same. One step for Undo. A one-line field gets spaces for line breaks and keeps its text if it
  doesn't take the result (length, validator).
- **Switches.** System Settings > Keyboard > Text Input, kept in `~/.config/shelf/textinput.conf`; open apps watch the file.

## Physical Ctrl

The Cmd layer (keyd/base.conf) sends Cmd+A as Ctrl+A, and physical Ctrl+A is Ctrl+A as well: with that alone an app can't tell them
apart. So keyd/apps.conf sends the eleven Emacs chords of physical Ctrl as Ctrl+Alt+Cmd+letter in Shelf's apps, and the engine takes
that chord. Cmd+A stays Select All, and Terminal and other people's apps get Ctrl+A as before.

This needs `shelf-keyd-appd`, which tells keyd the app in front. **Without that service physical Ctrl+A selects everything**, as
Cmd+A does. While Spotlight, a panel or a menu of the
desktop has the keyboard, the shell names itself (`org.shelf.shell`, Main.qml `keyboardApp`), so the chords work there too.

Emoji & Symbols: [emoji.md](emoji.md).

## Tests

CTest `shelfkit-typing` and `textedit-typing` (with a small dictionary of their own; a megabyte of text among them), `keyd-*` for the
chords, and `tools/dev/typing-e2e.py` with real keys in a nested session.

## Estimates

The reference pack shows neither the popover nor the underline. Sizes, colours and the order of the accents (written down from memory
of the US keyboard) are to be compared with a Mac: tokens `metrics.typing` and `color.typing`, `shelfkit/typing/accents.cpp`.

Third-party apps: [input-method.md](input-method.md), a prototype that is off.
