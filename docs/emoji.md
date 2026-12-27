# Emoji & Symbols

Ctrl+Cmd+Space (IDEA2.0.md 12.3) opens a glass panel beside the text cursor, else beside the pointer, else centred. Typing searches at
once, the arrows go through the grid, Return inserts, Escape clears the search and then closes. Press and hold, right-click or
Option+Down shows the skin tones; the last one chosen is kept. Recently used come first.

| Part | Where |
|---|---|
| Panel | `shell/emoji/EmojiPanel.qml`, made by the first opening |
| What is shown, where the choice goes | `shell/backend/emojipicker.cpp`, D-Bus `org.shelf.Shell /Emoji org.shelf.Emoji` |
| Names and keywords | `data/emoji/emoji.tsv`, made by `tools/gen-emoji.py`; read on opening, dropped on closing |
| Text cursor and password fields of other apps | `kwin/effects/glass/textfield.cpp`, `org.kde.KWin /ShelfTextField` |
| The receiving end in Shelf's apps | `shelfkit/typing/textbridge.cpp` |

The keys arrive from keyd as Ctrl+Meta+Space with nothing added to its files. Plasma's picker (not a dependency) asks for Meta+. and
Meta+Ctrl+Alt+Shift+Space, so it can't collide.

## Inserting

- **A field of the shell** (Spotlight): directly.
- **A field of a Shelf app:** the app is told over D-Bus and answers. No answer in 400 ms: pasted, as below.
- **Other apps and Terminal:** the emoji goes on the clipboard, the app gets its paste keys, and 400 ms after it has read it (3 s if
  nobody does) the clipboard is what it was. Of a picture one format is kept, PNG if there is one. The clipboard history leaves the
  emoji out.
- **Password fields, no window, or the window is gone:** copied only, and a banner says so.

**A password field is only known if the app tells KWin** through text-input, as Qt and GTK on Wayland do. XWayland apps don't, nor do
apps without text-input: there the emoji is pasted like Cmd+V would, and the panel opens at the pointer.

## Font

Drawn with what fontconfig gives for `emoji`: Noto Color Emoji. Emoji newer than that font are left out.

Settings: `~/.config/shelf/emoji.conf` (recently used, skin tones). An app's menu opens the viewer with `Show()`.

Tests: CTest `shell-emoji`; `tools/dev/emoji-e2e.py` with real keys in a nested session. Sizes (`metrics.emoji`) are estimates.
