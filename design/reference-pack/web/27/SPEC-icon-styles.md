# Clear and Tinted icons

Measured on 27-Golden-Gate-Apperance-Style-Clear-Light, -Clear-Dark, -Tinted-Automatic-Light and -Tinted-Automatic-Dark.png
(512 Pixels, @2x), all over the same wallpaper with the theme colour Multicolor. sRGB as in the file.

| | tile, opaque (Settings' sidebar) | ink on it (style tile) | tile on the Dock's glass | ink there |
|---|---|---|---|---|
| Clear, light | #7D7D7D; style tile #909090 at the top | #ECECEC | #9F8E88 where the glass beside it is #736466: white at 0.31 | #F8F4F2 |
| Clear, dark | #2B2B2B; style tile #383738 at the top | #D5D5D6 | #312521 there: black at 0.57 | #DDDBDA |
| Tinted, light | #0071EF; style tile #009CFF to #0084F1 | #92EFFF | #004A89 to #00376F, hardly see-through | #9CDBEA |
| Tinted, dark | #192737 | #1984E3 | #1D233F to #313742 | #1C88E9 to #3090ED |

- The sidebar's coloured icons of System Settings take the tile's colour too. Folders and the Trash keep theirs.
- One ink per icon in different strengths; what was the icon's background is the tile.
- Below the four styles: Light, Dark, Auto. With Tinted, "Folder color" is called "Icon, widget & folder color".

Shelf has flat pictures, not Apple's layers. It takes the art's edge for the background and gives a point the more ink the more it
differs from that (`oneInk` in shelfkit/src/icons.cpp), so shades inside a drawing differ from Apple's.
