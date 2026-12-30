Symbols of Shelf's own (24x24, `currentColor`), for a build without Apple's files (docs/icons.md). Apple's come before them when
`apple-assets/symbols` or the asset pack has them.

Rules: the same meaning as the SF Symbol of that name, never its outline. Lines 1.8 wide with round ends, 19 to 20 units high or wide,
centred. What is cut out of a filled shape is a `mask` with `#fff` and `#000`: `#000000` and `black` would take the text's colour.
`tools/tests/test_symbols.py` fails when the code uses a name that has no drawing here.

Drawn for Shelf, but for these 27, which are Lucide's (https://lucide.dev, npm `lucide-static` 1.96.0, ISC and in part MIT, see
`LICENSE.lucide`), at 93 % of their size with Shelf's line width; three of them are filled in:

| Symbol | Lucide |
| --- | --- |
| arrow.triangle.branch | git-branch |
| atom | atom |
| book | book-open |
| building.columns | landmark |
| camera.aperture | aperture |
| chevron.left.forwardslash.chevron.right | code-xml |
| clock.arrow.trianglehead.counterclockwise.rotate.90 | history |
| cube | box |
| curlybraces | braces |
| cylinder.split.1x2 | database |
| envelope | mail |
| hand.tap.fill | pointer (the hand) |
| key | key-round |
| key.fill | key-round |
| link | link |
| map | map |
| music.note.list | list-music |
| paintbrush.fill | paintbrush |
| person.crop.circle | circle-user-round |
| pointer.arrow.rays | mouse-pointer-click |
| printer | printer |
| rectangle.portrait.and.arrow.right | log-out |
| shippingbox | package |
| tablecells | table |
| text.page.badge.magnifyingglass | file-search |
| wand.and.stars | wand-sparkles |
| zipper.page | file-archive |
