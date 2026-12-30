# What is under which licence

Shelf's own code is under the [MIT licence](LICENSE), except for these parts:

| Part | Licence |
|---|---|
| `kwin/effects/` | [GPL-2.0-or-later](LICENSES/GPL-2.0-or-later.txt): the glass effect is a fork of KWin's blur |
| the Genie's mesh in `kwin/effects/genie` | taken from MIT code, [LICENSE.springboard](kwin/effects/genie/LICENSE.springboard) |
| symbols from Lucide in `shelfkit/symbols` | ISC, [LICENSE.lucide](shelfkit/symbols/LICENSE.lucide) |
| `data/dictionary` | WordNet's licence and CC BY 4.0, [LICENSE.md](data/dictionary/LICENSE.md) |
| `data/emoji` | Unicode licence, [LICENSE.txt](data/emoji/LICENSE.txt) |

**Not covered, and nobody may pass it on:** `apple-assets/`, `design/reference-pack/`, `design/references/`, Apple's logo in
`session/fastfetch/apple.txt`, and anything built from them (the `shelf-icons` package of such a build). They are Apple's.

Programs that link to GPL libraries (Preview with Poppler, Terminal with Konsole) are under the GPL as built programs; their source here stays MIT.
