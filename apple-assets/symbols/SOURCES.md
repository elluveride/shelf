# SF Symbols

`<name>.svg`: glyphs of Apple's SF Pro (SF-Pro.ttf 22.3d1e4 from developer.apple.com/fonts, `shelf-assets fetch-fonts`),
Medium weight, exported by tools/dev/gen-sf-symbols.py. Only symbols Shelf uses. Private repo only.
- names.json: symbol name -> character, SF Symbols 7, from github qzrzz/SF-Symbols-JSON.
- aliases.json: names Apple has since changed, from CoreGlyphs' name_aliases.strings (github boazy/sf-symbols-json).

`appstore`, `app.store`, `applications`, `airdrop`: drawn for Shelf after Apple's App Store and AirDrop marks, so they belong here and not
with Shelf's own symbols (shelfkit/symbols), which show a bag, four apps and a transmitter.
