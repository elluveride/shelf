# macOS 27 Golden Gate: Control Center, menus, Cmd-Tab switcher (measured pt spec)

Sources: 512 Pixels GG PNGs in this folder, 2816x1762 = @2x of a 1408x881 pt screen (1 pt = 2 px).
Method: PIL/numpy luminance profiles along rows and columns, plus bounding boxes on thresholded ink.
Font sizes were fitted against the local SF Pro Text/Display OTFs (ink width and cap height).
Values are ±0.5 pt unless marked "~". Shelf values come from `shell/controlcenter`, `shell/menubar`,
`shell/switcher` and `design/tokens.json`, and from the renders in `MacArch/screenshots` (1 px = 1 pt).
The diffs against Shelf are at the end of each section.

---------------------------------------------------------------------------------------------------
## 1. Control Center  (★ -Finder-Control-Center.png, -Finder-Control-Center-Edit.png; ../04 for no-pill position)

### Grid
| | value |
|---|---|
| columns | 4 |
| cell (1x1) | **64 x 64 pt** (rim to rim; circles measure 64-64.5) |
| gap (h and v) | **12 pt** (pitch 76 pt both ways; x pitch 152 px, y pitch 152 px) |
| grid width | 4·64 + 3·12 = **292 pt** (x 1101.5 → 1393.5) |
| right margin | **14.5 pt** from the screen edge |
| top | **43.5 pt** with no pill above (ref 04). With the transient "Screenshot recently" pill shown (ref 27), the pill is at y 40–64 and the tiles start at **70.5 pt**, 6.5 pt under the pill |
| Edit Controls button | 94.5 x 24 pt capsule, centred under the grid, **16.5 pt** below the Sound tile |
| CC menu bar item highlight | 40.5 x 21 pt capsule, y 4.5–25.5 (bar centre ≈ 15 pt) |

There's no container panel. Every module is its own glass shape, and the wallpaper shows in the 12 pt gaps.

### Default layout (row, col; size in cells)
| row | module | size | type |
|---|---|---|---|
| 0 | Wi-Fi | 2x1 | wide toggle: icon circle + title + subtitle (SSID) |
| 0–1 | Now Playing | 2x2 (140 x 140) | media module |
| 1 | Bluetooth | 2x1 | wide toggle ("On") |
| 2 | AirDrop | 2x1 | wide toggle ("Contacts / Only", wraps to 2 lines) |
| 2 | Stage Manager | 1x1 | circle button |
| 2 | Screen Mirroring | 1x1 | circle button |
| 3 | Dark Mode (circle.lefthalf) | 1x1 | circle button |
| 3 | Desktop/Dock (menubar.dock.rectangle-like) | 1x1 | circle button |
| 3 | Focus | 2x1 | wide toggle without subtitle, darker icon circle |
| 4 | Display | 4x1 (292 x 64) | slider module |
| 5 | Sound | 4x1 | slider module + AirPlay button |
| — | Edit Controls | capsule | text button |

### Shapes and radii (fitted from the corner arcs)
- 2x1 wide tiles: **capsule** (r = 32).
- 1x1: **circle** (r = 32).
- Now Playing 2x2: **r ≈ 28 pt** (not 32; the arc reaches the straight edge 56 px down).
- Display/Sound 4x1 sliders: **r ≈ 23 pt**. These are NOT capsules: the arc ends 44–46 px down a 128 px tall tile.
- The Edit button and the pill above the grid are capsules.

### Glass ("clear" CC variant, light appearance over a light-grey wallpaper)
- **No white tint.** Inside a tile the blurred backdrop is compressed toward mid-grey: in ≈ 0.64·out + 41 (L).
  So the tiles are **darker** than a bright wallpaper (151→138, 195→116) and lighter than a dark one (74→88).
  The effect is a neutral grey veil of ≈35% (#737373–#808080) over a heavy blur.
- Rim: a bright 1 px (0.5 pt) specular line on the top and bottom edges (L 196 against an interior of 83),
  and a 1 px darker hairline at the left and right extremes. There's no drop shadow.
- The edit-mode empty slots are the same glass circles (64 pt) with no content.

### Content (white ink in light appearance; CC does not switch to black text)
- **Wide toggle** (64 tall):
  - icon circle **36 pt**, inset 14 pt (vertically centred). ON = white #FFFFFF disc with an accent glyph (#007AFF);
    OFF (Focus) = a dark disc (black ≈25% over the tile: #8C7F77 on a #B7ACA5 tile) with a white glyph.
  - glyphs: wifi 19.5x14.5, bluetooth 11x18.5, airdrop 19x18, moon 17x17 pt.
  - title x = **57 pt** from the tile's left (6.5 pt after the circle). **13 pt semibold**; widths match
    SF Pro *Display* metrics, e.g. "Bluetooth" 55.5 pt. Colour white (~#E9E7E6 to #FFF).
  - subtitle **11–12 pt regular, also white** (not dimmed; "On" peaks at #F6EAE2). Line pitch 13.5 pt.
    The title-to-first-subtitle baseline is 15.5 pt.
- **Circle button**: glyph ~22 pt (dark mode 22x22, mirroring 27.5x22.5, Stage Manager ~25 wide), white.
- **Now Playing 2x2**:
  - artwork placeholder 39x39 at (14.5, 13.5), r ≈ 9–10, slightly darker than the tile (#847A74 vs #8B827B).
  - "Not Playing" 13 pt semibold at x 15, cap top 37 pt.
  - transport row centred at y 110.5: prev at x-centre 29.75, play at 70.5, next at 110.5.
    play ≈ 17x19, prev/next ≈ 22x13. Dimmed white (play ≈ 85%, prev/next ≈ 60%).
- **Slider tile** (Display, Sound):
  - title 13 pt semibold, x 17.5, cap top 13.5 pt.
  - leading symbol 15 pt (sun.min; speaker 9x13) at x 16; trailing symbol 16.5 pt (sun.max; speaker.wave.3 20x15),
    ending 16 pt from the right.
  - track: **4 pt** capsule; fill white 100%, empty white ≈35%. Track x from leading + 6.5 to trailing − 4.5.
    Centre y = **42 pt** from the tile top.
  - Sound: AirPlay button **30 pt** circle, light translucent (#C6C4C4 ≈ white 45%) with a **white** glyph,
    11.5 pt right inset, centre y 42.
- **Edit Controls**: 13 pt semibold (Display widths), white, on a 24 pt glass capsule.
- **"Screenshot recently" pill**: 159x24 capsule, 15 pt app icon at left, 13 pt semibold.

### Edit mode (-Edit.png)
- The grid stays in the same place.
- Every tile gets a **20 pt** remove badge (dark grey disc, white minus 8 pt wide x ~1.5 pt) centred at (8.5, 7.5)
  from the tile's top-left, i.e. on the corner arc.
- Two extra rows of empty 64 pt glass circles continue the 76 pt pitch.
- A "controls gallery" window (sidebar of categories, Suggestions grid, Done button) opens to the left.

### Diff vs Shelf (tokens.metrics.controlCenter, CCTile/CCWide/CCSlider/NowPlaying)
| item | GG ref | Shelf | action |
|---|---|---|---|
| cell | 64 | 62 | → 64 |
| gap | 12 | 12.5 | → 12 |
| grid width | 292 | 285.5 | follows |
| right margin | 14.5 | 12 | → 14.5 |
| top (no pill) | 43.5 | 43 (28+15) | ok |
| NP 2x2 radius | ~28 | 31 | → 28 |
| slider tile radius | ~23 (rounded rect) | min(31, h/2) = capsule | → 23 |
| glass tint | grey veil (~35% mid-grey), darkens bright backdrops | `ccTint` white α0.14 (always lightens) | neutral/grey veil |
| text in light mode | white | `ink` = black 0.85 in light | always white |
| subtitle colour | white | ink2 (60%) | → white ~90% |
| icon circle | 36 | 35 (`iconCircle`) | → 36 |
| OFF icon circle | black ≈25% overlay | white 0.18 | → dark |
| circle-button glyph | ~22 pt | pointSize 19 | → ~21–22 |
| title font | 13 semibold (Display widths) | bodyEmphasized 13 semibold Text | ok (Text is ~10% wider) |
| subtitle font | 11–12 regular | subheadline 11 | ok |
| AirPlay button | 30 pt translucent light disc, white glyph | 26 pt white disc, accent glyph | change |
| slider title y | cap top 13.5 (box y ≈ 10) | y 8 | +2 |
| slider symbols | lead 15 pt, trail 16.5 pt | 11 / 13 | larger |
| slider track centre | 42 from top | ≈ 35+lead/2 ≈ 41 | ok |
| NP art | 39 at (14.5, 13.5) | 40 at (14, 14), white 0.16 fill | fill → slightly dark |
| NP transport | centres 29.75 / 70.5 / 110.5, y 110.5 | row spacing 22, bottomMargin 16 | spread 40 pt apart |
| Edit button | 94.5x24, 16.5 below Sound | ≈95x24, 18.5 below | gap → 16.5 |
| rim | 0.5 pt bright top/bottom specular | shelf-glass specular | check |
| edit mode | badges + empty slots | none | missing |

---------------------------------------------------------------------------------------------------
## 2. Menus  (★ -About-This-Mac-Menu, -Finder-Menu, -Go-Menu, -Time-Machine-Menu, -Apperance-{Light,Dark}-*)

### Panel geometry (identical in all 5 menus measured)
| | value |
|---|---|
| top | **y = 31 pt** (title pill bottom 26.5, so a 4.5 pt gap) |
| left | **1–1.5 pt left of the menu-title pill's left edge** (Finder pill 39.5 → panel 38; Go 234 → 233; TM extra ≈ 3.5) |
| corner radius | **≈ 11 pt** (arc ≈ 22 px; continuous corner) |
| vertical padding | **5 pt** top and bottom |
| item height | **24 pt** |
| separator item | **11 pt** tall, a 1 pt line centred, inset **16 pt** left and right from the panel edge |
| highlight | inset **5 pt** left/right (full row height 24), **radius ≈ 6 pt** (concentric with 11), flat solid accent, no gradient |
| text left (no glyph) | **16.5 pt** from the panel edge (ink; ≈16 layout) |
| right padding | key glyph left-aligned at ≈ panel.right − 26 pt; the widest key ink ends 15.5–19 pt from the right |
| submenu chevron | SF chevron.right ~5.5x9 pt, semibold, **primary** colour, right edge 21 pt from the panel right |
| font | **13 pt regular** SF Pro (cap 9.5 pt ink; widths ≈ 3% under static SF Pro Text 13 → normal tracking) |

Heights check exactly. Finder menu = 5 + 7·24 + 4·11 + 5 = 222 pt (measured 222).
TM menu = 5 + 4·24 + 3·11 + 5 = 139 pt (measured 139).

### Width rule (measured widths: Finder 202, Go 238, Apple 284, Notes 252, Time Machine 220)
width = 16.5 + [glyphColumn + 10 if any item has a glyph] + widest label + (if shortcuts: ≥ ~24 gap +
modifier column + key column ≈ 10) + ~16–19.
- With no shortcuts (TM): 16.5 + label + 17.5.
- There's **no fixed 220 minimum**: the Finder menu is 202 pt wide.
- Alternate (⌥) items are included in the sizing: the Apple menu is wider than its visible labels need,
  because of Log Out's ⌥⇧⌘Q alternate.

### Glyphs (Golden Gate removed most)
- When any item in a menu has an SF glyph, the menu gets a **glyph column**:
  - it is the width of the widest glyph (Apple/Go ≈ 15 pt, Finder ≈ 11 pt), and glyphs are centred in it.
  - the glyph column starts at 16.5. Text on glyph rows starts at column end + 10
    (Apple/Go **41.75**, Finder **37**).
  - **items without a glyph are NOT indented**. They stay at 16.5, even in the same menu.
- Which items keep glyphs:
  - Apple menu: About This Mac (laptop), System Settings… (gear), App Store (A). Only the top 3.
    Everything else is text-only: Recent Items ›, Force Quit… ⌥⌘⎋, Sleep, Restart…, Shut Down…,
    Lock Screen ⌃⌘Q, Log Out <user>… ⇧⌘Q.
  - Finder app menu: Settings… (gear) and Empty Trash… (trash). About/Services/Hide*/Show All are text-only,
    and there is **no Quit Finder** item.
  - Notes app menu: Settings… (gear) only.
  - Go menu: the 12 location items (Recents, Documents, Desktop, Downloads, Home, Computer, AirDrop, Network,
    iCloud Drive, Shared, Applications, Utilities). Back/Forward/Enclosing Folder/Recent Folders/Go to Folder…/
    Connect to Server… have no glyph.
  - Menu bar extras (Time Machine): text only. The first item is a disabled status line.
- Glyph size ≈ 11–15 pt wide, ~11 pt tall, same colour as the label.

### Shortcut column
- Shortcuts are separate glyphs with visible spacing (⇧ ⌘ F), not a tight string.
- Modifiers are right-aligned, ending ≈ 30.5 pt from the panel right. The key glyph is left-aligned in a key
  column at ≈ panel.right − 26 (K/F/H/I/[ all start there).
- Colour: **tertiary/vibrant grey for every shortcut, enabled or not**. It is the same tone as disabled labels.
- On the highlighted row the shortcut turns white.

### Colours (measured; menus use vibrancy, so greys pick up the backdrop hue)
| role | light | dark |
|---|---|---|
| label | ≈ black 88% (#211B17 over beige) | ≈ white 90% (#E7E2DF) |
| disabled label | tertiary (#A28771 on #DFC2A8 ≈ black 25–30%) | #89796F on #5E4531 (≈ white 25–30%) |
| shortcut | same as disabled (#A7937F) | same (#8D7D6E) |
| separator | ≈ black 8–10% (#CDB5A2 on #DFC2A8) | ≈ white 10–12% (#706254 on #5E4531) |
| chevron | primary (#262627) | primary (#E3E3E3) |
| highlighted text and shortcut | #FFFFFF (white for every accent, including yellow) | #FFFFFF |

### Highlight colour per accent (flat, sd 0; Notes menu, About Notes row)
| accent | light | dark |
|---|---|---|
| Automatic / Blue | #007AFF | #007AFF |
| Purple | #953D96 | #A550A7 |
| Pink | #F74F9E | #F74F9E |
| Red | #E0383E | #FF5257 |
| Orange | #F7821B | #F7821B |
| Yellow | #FFC726 | #FFC600 |
| Green | #62BA46 | #62BA46 |
| Graphite | #989898 | #8C8C8C |
| This Mac (wallpaper-derived) | #98A8D9 | #98A8D9 |

These are the classic NSColor.controlAccentColor values, **not** the systemBlue/systemPurple palette.

### Glass
- **Light**: heavy blur plus saturation, then a white veil of ≈70–75%.
  - The panel is near white (#F5F5F5) over a beige wallpaper. Backdrop hue bleeds through strongly
    (#B4AECC over the purple widget, #EAF8FF over the blue Notes selection).
  - A 0.5 pt darker outline outside the edge, and a faint bright top inner line.
  - Soft shadow ≈ 4 pt, low alpha.
- **Dark**: blur plus saturation, then a **dark veil (≈40% black) rather than an opaque grey fill**.
  - The backdrop colour stays visible: #5E4531 over the brown wallpaper, #394C60 over the blue selection.
  - Edges: a near-black 0.5 pt outer hairline, and a 0.5–1 pt light inner rim (white ≈25%, brightest on the top edge).
- Glass is per panel with the same radius as the panel (11).

### Menu-bar title (open state)
- Capsule-ish pill 24 pt tall (y 3–26.5), ≈ 10–11 pt horizontal padding around the title ("Finder" pill 69.5 wide,
  "Go" 45.5).
- Neutral translucent fill (white ≈20% on dark wallpaper).

### Diff vs Shelf (MenuPanel.qml / MenuPopup.qml / Menus.js, render dock-context-menu.png)
| item | GG ref | Shelf | action |
|---|---|---|---|
| item height | 24 | 22 | → 24 |
| separator item | 11 / 1 pt line / 16 inset | 11 / 1 px line / 15 inset (10 + 5) | ≈ ok (→ 16) |
| vertical padding | 5 | 5 | ok |
| panel radius | ≈11 | 8 (`menuRadius`, glass `shelf-dropdown` 8) | → 11 (both) |
| highlight radius | ≈6 | 5 | → 6 |
| highlight inset | 5 | 5 | ok |
| text left | 16.5 | 25 (col x 5 + leftMargin 20) | → 16 layout (leftMargin 11) |
| glyph column | only when the menu has glyphs; glyph rows shift text to 37–42; others stay at 16.5 | no glyphs at all; fixed 20 pt check column always reserved | add optional `icon`; drop the reserved indent (draw the checkmark into the glyph column only when needed) |
| min width | none (202 seen) | 220 | drop the minimum, or lower it to ~ label-based |
| width formula | 16.5 + label + ≥24 + mods + key col + ~16 | label + shortcut + 40 + 34 | use the column rule |
| shortcut render | spaced glyphs; modifiers right-aligned, key in its own left-aligned column | one right-aligned string ("⌥⌘H") | split modifiers and key |
| shortcut colour | tertiary (= disabled tone) | labelSecondary | → labelTertiary |
| chevron | chevron.right ~9 pt tall, semibold, **primary**, 21 from right | "›" in title3, labelSecondary (renders 3x6 px) | SF chevron.right, primary |
| panel y | 31 (4.5 below title pill) | 30 (bar 28 + 2) | +1 |
| accent hexes | table above (both modes) | blue dark #0A84FF, purple #AF52DE/#BF5AF2, pink #FF2D55, red #FF3B30/#FF453A, orange #FF9500, yellow #FFCC00/#FFD60A, green #28CD41/#32D74B, graphite #8E8E93/#98989D | replace with the table; add "This Mac" |
| glass light | white veil ≈70–75% over a saturated blur | glassTint alpha + 0.18 rectangle + 1 px border (black 0.10) | lower the opacity so hue bleeds through |
| glass dark | ≈40% black veil, hue visible, black outer + light inner rim | #1C1C1E at ≈0.8 + white 0.16 border | lower the opacity; add the black outer hairline |
| content | Finder app menu has no Quit; Apple menu top 3 have glyphs | appMenu() adds "Quit <app>" (disabled for Finder), no glyphs | remove Quit for Finder; add glyphs for About/System Settings/App Store/Settings…/Empty Trash… and Go locations |
| font | 13 regular | bodyFont 13 regular | ok |

---------------------------------------------------------------------------------------------------
## 3. Cmd-Tab app switcher  (★ -Finder-App-Switcher.png: Terminal, Finder (selected), System Settings)

| | value |
|---|---|
| panel | **445 x 174 pt** for 3 apps, **centred on screen** (x 481.5–926.5, y 354–528) |
| panel radius | **≈ 55 pt** (arc ≈110 px). Rounded rect, not a capsule; concentric with the selection (27 pt inset + 28 ≈ 55) |
| slot pitch | **134 pt** per app (= 120 selection + 14) |
| side padding | **21.5 pt** to the first slot (37 pt to the first icon art) → width = 43 + 134·n |
| icon | art **104 pt** (art/0.805 → **128 pt canvas**, i.e. the macOS default large icon), art top 35.5 pt from the panel top |
| selection | **120 x 120 pt** rounded square, **r ≈ 30**, centred on the icon (art inset 8 pt), top 27 pt from the panel top. Fill ≈ **black 25%** over the glass (229 → 171), flat, no border |
| label | app name **below** the selection, centred on it: **14 pt semibold** (Display widths: "Finder" 40 pt, cap 10 pt). Cap top 6.5 pt under the selection, baseline 11 pt above the panel bottom. Colour primary (≈ black 85% in light) |
| glass (light) | light, clear: in ≈ 0.70·out + 50 (white page → #E5E5E5, dark Terminal 85 → 110). A ≈30% mid-grey veil over a strong blur; desaturated on neutral backdrops, while vivid backdrop hues (blue folders) show through. Bright 0.5 pt rim, soft shadow |
| height | 27 + 120 + ~27 (label band) = 174 |

### Diff vs Shelf (Switcher.qml, tokens.metrics.switcher; no Shelf render was supplied, so this is from source)
| item | GG ref | Shelf | action |
|---|---|---|---|
| icon | 128 canvas (104 art) | `icon` 96 | → 128 (scale down only when n·134 + 43 > screen − 80) |
| slot | 134 pitch, 120 selection | tile = 96 + 2·12 = 120, pitch 120 (no gap) | pitch 134 (selection 120 + 14 spacing) |
| padding | 21.5 side, 27 top | 18 | → 21.5 / 27 |
| panel height | 174 | 120 + 36 + 22 = 178 | → 174 |
| panel radius | ≈55 | `radius` 28; glass `shelf-switcher` 24 | → 55 (both, or concentric = 27 + 28) |
| selection radius | ≈30 | `tileRadius` 20 | → 28–30 |
| selection fill (light) | black ≈25% | black 0.10 (dark: white 0.16) | → 0.25 (dark ≈ white 0.20, unverified) |
| label | under the **selected** icon, 14 semibold, 6.5 below the selection | anchors.horizontalCenter on the panel overrides the x binding, so it is always panel-centred; bodyEmphasized 13 | remove the anchor so the x binding wins; 14 pt semibold |
| glass | light clear grey veil ≈30% | Capsule (regular glass) | use the clear/CC-like variant |

---------------------------------------------------------------------------------------------------
Unverified: no dark-mode CC or switcher shot exists in the library. The dark switcher selection and dark CC tint
are extrapolations. The menu font measures 13 pt; the 13.5 cap reading is ink anti-aliasing.
