# Golden Gate Music: measured spec

Measured Dec 26 2026 on `27-Golden-Gate-Music.png` (512 Pixels, light, "Albums", nothing playing, 2470 x 1650 px, 2 px = 1 pt; the
window starts at pixel 112,76 and is 1123 x 713 pt). All places are points from the window's top left corner. Compare a capture with
`tools/dev/music-reference.py`. There is no macOS 27 picture of Music with a song playing, of its lyrics, of Up Next, of the full
screen player or of the dark look: whatever Shelf shows there is an estimate, listed at the end.

## Window

| | x, y, width, height | Colour |
|---|---|---|
| Sidebar, edge to edge, no line at its right | 0, 0, 200, 713 | #ECEBEB to #EEEDED (wallpaper behind it) |
| Page | 200, 0, 923, 713 | #FFFFFF |
| Line below the top bar | y = 52, half a point | #E5E5E5 |
| Traffic lights | first disc 19, 19, 14, 14; 23 apart | SPEC-window-chrome.md |

## Sidebar

Rows are 32 high without gaps; the first (Search) starts at y = 52. A heading takes 32 as well.
Order: Search, Home, Radio; Library: Recently Added, Artists, Albums, Songs; Store: iTunes Store; Playlists: All Playlists, then the
smart playlists; the account at the foot. (New is missing in this picture: without a subscription Music shows none.)

| | Place | Look |
|---|---|---|
| Selected row | 10 to 190, corners 8 | #D7D6D6, label semibold |
| Icon | middle at x = 37.6 | outline 1.6 thick, #F31E36 |
| Label | x = 55 | SF Pro 13 regular, black |
| Heading | x = 17, letters' middle 22 below its top | SF Pro 11 semibold, #858484 |
| Account | picture 28 round at 18, middle 32 above the window's edge; name at x = 52.5 | 13 semibold, black |

Icons, each x, y (in its row), width, height: magnifier 29.5, 8.5, 16, 16; house (door filled) 29.5, 8, 17, 17.5; radio waves 27, 9, 21, 14.5;
clock 29.5, 8, 16.5, 16.5; microphone on a stand (head filled) 29.5, 8.5, 16.5, 17; stack 30.5, 6, 14.5, 19; note (filled) 33, 8, 10, 16.5;
nine squares 29.5, 8.5, 16.5, 16; gear 29, 8, 17.5, 17.5.

## Top bar

| | x, y, width, height | Look |
|---|---|---|
| Title | 220.5, letters' middle at 26 | 13 semibold, #595959 |
| Filter button | 849.5, 8, 36, 36 | round glass |
| Find field | 894, 8, 221, 36, corners 18; 8 from the window's edge | words 13 regular #7F7F7F at 927.5; magnifier 12.5 wide at 905.5 |

## Page

Cover 233, 82, 200, 200, corners 8: 33 from the sidebar, 30 below the line. Title 13 regular, its capitals 7.5 below the cover;
artist 13 regular grey, 16 lower.

## The player

A capsule of glass over the page: 311.5, 640, 700, 54; round ends; 111 from both sides of the page, 19 above the window's edge.

| | x, width, height | Colour |
|---|---|---|
| Shuffle | 328, 13, 10.5 | #BCBCBC (nothing to play) |
| Previous | 352.5, 19, 11 | #DADADB |
| Play | 386.5, 18.5, 21 | #DADADB |
| Next | 417.5, 19, 11 | #DADADB |
| Repeat | 448.5, 12, 10.5 | #BCBCBC |
| Apple's logo in the middle | 652, 20.5, 25 | #BCBCBC |
| Lyrics (speech bubble with quotes) | 864, 19, 17.5 | black |
| Up Next (three lines with dots) | 902, 17.5, 12.5 | black |
| AirPlay | 939, 17.5, 17 | black |
| Volume | 972.5, 24, 17 | #464646 |

All stand on y = 667. Glass over white: #FEFDFE in the middle, #F9F9F9 from 7 to 13 below the upper edge (gone at 22) and along the two
ends (gone at 24). Hairline half a point: #E8E7E8 above and below, #BEBEBE at the ends. Shade below it: #FCFCFC, gone after 10.
The find field is made of the same glass.

## What Shelf does otherwise, and why

- "New" is there: YouTube Music has that page. No Store. No AirPlay and no filter button: they could do nothing. Lyrics and Up Next
  therefore stand one place (37) further right.
- A note instead of Apple's logo; with nothing playing Lyrics and Up Next are grey too, because YouTube has none then.
- YouTube Music's page has no find field for one page: the field searches everything and says "Search", not "Find in Albums".
- Beside the capsule nothing of YouTube's shows. Better Lyrics' small bar (source, translation, timing, own window) stands 12 from the
  pane's right edge on the capsule's line, and above the capsule where the pane lies below it (windows under 1100 wide).
- A film shows in the full player and at the head of the pane, never as YouTube's floating picture over the page; an advert keeps
  its picture there, with its words and Skip.
- A song playing: cover 38, title 12 semibold, artist 11, time line 3; played and left in place of the artist under the pointer.
- Pane for Lyrics and Up Next 320 wide, over the album's colours; the full player covers the window.
- Dark: Shelf's window colours (SPEC-window-chrome.md) and the red of music.apple.com's dark style sheet, #FA2D48.
