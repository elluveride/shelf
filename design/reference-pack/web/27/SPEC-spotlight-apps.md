# macOS 27 Golden Gate: Spotlight + Apps, measured pt spec

Measured Dec 2026 from the 512 Pixels @2x PNGs (2816x1762 = 1408x881 pt, 2 px = 1 pt):
`27-Golden-Gate-Spotlight-Search-v2.png` (typed, chips, results), `-Spotlight-Actions.png` (action mode, one row),
`-Apps.png`, `-Apps-Category.png`. Empty state: only `web/06-spotlight-dark.jpg` (a 270 px thumbnail, so layout only, no measurements).
Method: row and column luminance profiles and edge finding (PIL/numpy). Corner radii come from least-squares circle fits of the edge.
Font sizes come from fitting ink widths of known strings against the local SF Pro Text/Display OTFs with HIG tracking, cross-checked against cap height.
All coordinates are screen pt. Precision is about ±0.5 pt for geometry. Glass colours are approximate because they depend on the wallpaper behind them.

Shelf state compared: `screenshots/spotlight.png`, `screenshots/apps-view.png`, `shell/spotlight/Spotlight.qml`,
`shell/apps/*.qml`, `design/tokens.json` (metrics.spotlight, metrics.apps).

---

## 1. Spotlight

### 1.1 Structure
There are two separate glass bodies with a gap between them, not one capsule that grows:
1. **Search pill**: a near-black capsule.
2. **Results panel**: a medium-tint rounded rect below the pill. It is only present when there is something to show (chips and/or rows).

Pill-to-panel gap: **11 pt** (pill bottom 224, panel top 235.25).

### 1.2 Search pill
| property | value |
|---|---|
| x / width | 444 – 964, **520 pt**, centred on the screen |
| y / height | 138 – 224, **86 pt** (macOS top = 138 pt = 0.157 of the screen height. Shelf keeps the owner's centred placement, so only the size changes) |
| radius | **43 pt** (true capsule; circle fit matches h/2) |
| fill | near-black **vertical gradient**: top ≈ rgb(7,7,7) (≈ 96 % black), bottom ≈ 55–65 % black over the wallpaper (lum 60–95 over a ~190 wallpaper). It is not a flat tint. |
| rim | 0.5 pt grey top edge (lum ~45–55) and a faint lighter bottom edge (+15–20 lum). No uniform white border. |
| query text | **SF Pro Display Regular 23 pt** (cap 16 pt; ink-width fit "Golden" = 133 px ⇒ Display Reg 23), white 100 % |
| text x | **483 pt** (39 pt inset from the pill's left edge) when there is no leading glyph. Cap centre = pill centre (181 pt). |
| leading glyph (Apps / Actions modes) | about 26.5 x 23.5 pt, left edge at 476.5 (32.5 inset), centre x 489.75. The text then starts at **518.5 pt** (15.5 pt after the glyph). Glyph colour = secondary (~white 55 %). |
| search glyph | **none** in the typed state (no magnifying glass) |
| trailing control | Apps: "•••" (3 dots of 3.5 pt, 17.5 pt wide group, right edge 37 pt inset, white ~35 %). Actions: blue "+" in a small dark circle. Empty state (ref 06): mic glyph at the right. |
| caret | **white**, 2 pt wide, 24 pt tall (169–193) centred on the text, with a soft white glow of about 2 pt |
| placeholder | ref 06 (empty): "Search or Ask" in secondary white. Apps mode uses "Applications" at ~72 % white (lum 194 on 42), same 23 pt font. |

### 1.3 Results panel
| property | value |
|---|---|
| x / width | 444 – 964, **520 pt** (same as the pill) |
| top | 235.25 |
| radius | **36 pt** (circle fit 35–36) |
| height | content-driven. One row, no chips (Actions): **85 pt** = 11.5 + 62 + 11.5. With chips + 5.5 rows (Search-v2) it is cut at 409.5 pt (bottom 644.5) and the rest scrolls. Max ≈ **410 pt**. |
| glass | **medium tint, not near-black**: the wallpaper stays visible, darkened ~20–25 % (lum 190→143, 157→128), neutral-warm, blurred |
| rim | 0.5 pt darker outline (≈ −30 lum against the inside) plus a faint top highlight |

### 1.4 Filter chips (typed state, top of the results panel)
| property | value |
|---|---|
| row top | 254.75 (**19.5 pt** below the panel top) |
| height / radius | **26 pt**, capsule (13) |
| left / right inset | **18.5 pt** from the panel edges |
| gap | **6 pt** |
| horizontal padding | **12 pt** each side |
| font | **SF Pro Text Regular 15 pt** (cap 11, "Dictionary" 137 px), white ~95 % |
| fill | white ≈ **9 %** over the panel (+12 lum) |
| content | per-source scopes: Dictionary, Preview, Siri, Screenshot, Notes, Photos (they fill the row) |

### 1.5 Result rows
| property | value |
|---|---|
| first row top | 295 pt (**14 pt** below the chips). With no chips: **12 pt** below the panel top. |
| row height | **62 pt** (selection height) |
| row pitch | **63.5 pt** (≈ 1.5 pt spacing) |
| icon | **36 pt art** (35.5–36 measured; canvas 44 pt for 824/1024-grid icons), left edge **470 pt** (26 pt from the panel edge, 14 pt from the highlight edge), vertically centred |
| file icons | thumbnail plus a ~12 pt app badge at the lower right |
| title | **SF Pro Text Regular 17 pt** (ink-width fit "Golden Gate Bridge" 295 px, "Notes" 87 px, "Stephen Hackett" 252 px; cap 12 pt), **white 100 %**, x **524 pt** (18 pt after the icon art), cap top 14 pt below the row top |
| subtitle | **SF Pro Text Regular 15 pt** (cap 10.5, "Results" 98 px), white ≈ **60 %**, baseline **22 pt** below the title baseline. Segments are separated by " · " and can include an inline folder glyph. Elided with "…". |
| single-line rows | title only, vertically centred (Actions contact row) |
| trailing accessory | optional 32 pt square thumbnail, radius ~7, right edge 25.5 pt from the panel edge |
| selected highlight | rect x **456 – 952** (**12 pt** inset each side, 496 wide), **62 pt** tall, radius **24 pt** (fit 23.5; concentric with the panel's 36 − 12), fill white ≈ **10 %** (+10–14 lum), no border |
| selection affordance | no ↩ glyph, no keyboard shortcut text |
| section headers | **none**: the list is flat and scopes live in the chips |
| divider between pill and list | none (the bodies are separate) |

### 1.6 States
- **Empty** (ref 06, low-res): a "Search or Ask" placeholder with a mic at the right, then a list of scopes: Applications ⌘1, Files ⌘2, Actions ⌘3, Clipboard ⌘4. Each has a line glyph and the shortcut right-aligned in secondary. The row style should follow 1.5, with a single-line 17 pt title and glyphs at the icon slot (~20 pt symbol centred in the 36 pt slot). This is unmeasurable from the thumbnail, so it is inferred from the GG geometry above.
- **Typed**: chips row, then result rows. The pill shows only the query text and caret.
- **Scope/category token in the pill** (Apps-Category): a rounded-rect token around the scope name, 26.5 pt tall (169–195.5), x 521.5–742, radius ≈ 6, fill white ≈ 7 % (lum 58 on 42), text 23 pt white with about 3 pt left / 7 pt right padding. The caret follows after 11 pt.
- **Action mode**: the app icon (Messages, ~24 pt) is the leading glyph. Parameter tokens are blue text (system blue) on a dark rounded token. The results panel holds one 62 pt row.

---

## 2. Apps view (Launchpad replacement)

### 2.1 Structure
It is the **Spotlight pill + one large results panel**. There is no full-screen dim, no Suggestions header and no category folder tiles.
The desktop, widgets and Dock all stay visible and undimmed.

### 2.2 Pill
Same geometry as 1.2 (444–964 x 138–224, capsule 43). Its contents:
- Leading **App Store "A" glyph** (secondary), then "**Applications**" in Display Regular 23 at ~72 % white (it acts as the placeholder; typing replaces it). Trailing "•••".
- With a category: the category name becomes a token (1.6) and the caret sits after it.

### 2.3 Panel
| property | value |
|---|---|
| x / width | 282 – 1125, **843 pt**, centred |
| y / height | 235 – 754.5, **519.5 pt**, **fixed** (the category view keeps the full height even with 2 rows) |
| radius | **36 pt** (fit 35–37) |
| glass | same as the Spotlight results panel (1.3) |

### 2.4 Category tabs (replace the category tiles)
| property | value |
|---|---|
| y | 255.5 – 280.5: **25 pt** tall, capsule, 20.5 pt below the panel top |
| x | 300 – 1107: **18 pt** insets; the tabs fill the row |
| gap | **5 pt** (5–6) |
| padding | **12 pt** |
| font | **SF Pro Text Regular 15 pt** ("Utilities" 99 px), white |
| fill | white ≈ **9 %** (+12 lum) |
| order | Utilities, Productivity & Finance, Creativity, Information & Reading, Social, Entertainment, Other |
| on click | the tab name becomes the pill token and the tabs row hides (2.6) |

### 2.5 Grid
| property | value |
|---|---|
| columns | **7** |
| column pitch | **115 pt**. Column centres 359, 474, 589, **704** (screen centre), 819, 934, 1049. |
| icon | **60.5 pt art** (658–779 px). AppIcon size = **75 pt canvas** for 824/1024-grid art (60 if the PNG is full-bleed). |
| row 1 | recents/suggestions (System Settings, Notes, Reminders…), **no header**. Icon top **315 pt** (34.5 below the tabs). |
| label | **SF Pro Text Regular 13 pt** (fits "System Settings" 194 px, "Notes" 68 px, "Reminders" 126 px), white 100 %, centred, single line, tail-elided ("System Informat…"). Cap top **11.5 pt** below the icon art bottom. Width ≤ ~107 pt. No visible text shadow. |
| divider | after row 1: 1 pt line, white ≈ **22 %**, y **413**, x 302 – 1105.5 (**20 pt** insets) |
| row 2 | icon top **432.5 pt** (19.5 below the divider) |
| row pitch | **102 pt** (rows 2+), A–Z order, scrolls inside the panel (cut at the panel bottom) |
| hover/selection | not shown in the refs |

### 2.6 Category view (Apps-Category)
No tabs and no divider. The grid starts at icon top **255 pt** (20 pt panel padding) with the same 115 x 102 pitch and the same label font.
The panel stays 519.5 tall.

### 2.7 Search
Typing in the pill filters into the same 7 x 115 x 102 grid inside the panel. A query that fits no app should show "No Results" centred in the panel
(not in the refs; keep secondary 17 pt).

---

## 3. Differences: Shelf now → macOS 27 (change list)

| # | surface | property | Shelf now | macOS 27 |
|---|---|---|---|---|
| 1 | Spotlight | structure | one capsule (bar + list, 1 px divider) | separate pill + results panel, 11 pt gap, no divider |
| 2 | Spotlight pill | width | 600 (`spotlight.width`) | **520** |
| 3 | Spotlight pill | height | 52 (`spotlight.height`) | **86** |
| 4 | Spotlight pill | radius | 26 (h/2) | **43** (h/2) |
| 5 | Spotlight pill | y | 335 (topFraction 0.38, owner pref) | 138 (0.157). Keep the owner's centring, but pill-top + 86 + 11 drives the panel. |
| 6 | Spotlight pill | fill | flat rgb(18,18,20) α 0.88 | vertical gradient: black ~96 % at the top → ~60 % at the bottom |
| 7 | Spotlight pill | border | 1 px white 16 % all round | 0.5 pt grey top rim + faint light bottom rim |
| 8 | Spotlight pill | query font | Tokens.fontFamily 20 px, letterSpacing −0.45 | **SF Pro Display Regular 23**, HIG tracking (−0.17) |
| 9 | Spotlight pill | text inset | 22 | **39** (no glyph) / 74.5 after a glyph |
| 10 | Spotlight pill | caret | #7fd3ff, 2 px | **white**, 2 pt x 24 pt, soft white glow |
| 11 | Spotlight pill | search glyph | none | none (match). Apps/Actions modes have a leading glyph at 476.5–503 pt. |
| 12 | Spotlight pill | mic | mic.fill 15 pt, inset 20, always shown | only in the empty state (ref 06). Hidden once typing. |
| 13 | Spotlight pill | scope chip | inside the pill, 24 tall, r 12, white 14 %, 11 pt semibold | token **26.5 tall, r ≈ 6, white ≈ 7 %, 23 pt regular text**, 3/7 pt padding |
| 14 | Spotlight panel | glass | same near-black as the pill | **medium tint**: wallpaper visible, ~20–25 % darker, blurred; 0.5 pt darker rim |
| 15 | Spotlight panel | radius | (shares the 26 capsule) | **36** |
| 16 | Spotlight panel | max height | 520 list | ≈ **410** total panel |
| 17 | Spotlight panel | padding | list margins 8 L/R, 4 top | 12 L/R to the highlight, 12 top (19.5 to the chips) |
| 18 | Spotlight chips | presence | none | typed state: scope chips row, **26 tall capsule, 18.5 insets, 6 gap, 12 padding, Text Reg 15, white 9 %**, 14 pt to the first row |
| 19 | Spotlight rows | height | 36 (rowHeight 32 + 4) | **62**, pitch 63.5 |
| 20 | Spotlight rows | icon | 24 at x+12 | **36 art (44 canvas)**, art left 26 pt from the panel edge |
| 21 | Spotlight rows | title | Body 13 pt, white 92 % | **Text Regular 17**, white 100 %, x = panel + 80 |
| 22 | Spotlight rows | subtitle | none (calc only: caption1 10) | **Text Regular 15, white ~60 %**, baseline +22 below the title |
| 23 | Spotlight rows | highlight | white 14 %, radius 9, inset 9, 34 tall | **white ~10 %, radius 24, inset 12, 62 tall** |
| 24 | Spotlight rows | return glyph | ↩ on the hot app row | none |
| 25 | Spotlight rows | Ask row text | "term  – Ask Jarvis" on one line | title = query, subtitle "Ask Jarvis" (2-line row style) |
| 26 | Spotlight | section headers | none | none (match) |
| 27 | Spotlight empty | rows | 4 category rows at 36 pt, ⌘ keys | same 4 scopes (ref 06), 62 pt rows, 17 pt titles, keys secondary |
| 28 | Apps | structure | full-screen dim (black 38 %), Launchpad-like | **no dim**: Spotlight pill + one 843 x 519.5 panel (r 36), desktop visible |
| 29 | Apps | search field | 300 x 34 pill at y 64, r 17, white 12 %, magnifier 12 pt, "Search" 13 pt | **the Spotlight pill** (520 x 86 at Spotlight y), App Store glyph, "Applications" 23 pt at 72 %, "•••" trailing |
| 30 | Apps | header | "Suggestions" Title3 semibold | none (row 1 is unlabelled recents + 1 pt divider white 22 %, 20 pt insets) |
| 31 | Apps | categories | 176 pt tiles, r 36, white 10 %, 3 icons + mini-grid, gap 30 | **tabs row**: 25 pt capsules, Text Reg 15, white 9 %, 5 gap, 12 padding, 18 insets. No folder tiles. |
| 32 | Apps | grid columns | suggestions 7 x 124 pitch; results 7 x 140 cells | **7 x 115 pt** pitch, centred on the screen |
| 33 | Apps | icon size | 64 (suggestions) / 80 (results) | **60.5 art ⇒ AppIcon 75 canvas** |
| 34 | Apps | row pitch | 98 (64+34) / 130 | **102**; row 1→2 = 117.5 (divider) |
| 35 | Apps | label font | subheadline 11 pt, Raised shadow | **Text Regular 13**, white, no shadow; cap top 11.5 below the art |
| 36 | Apps | label gap | 6 under the canvas | 11.5 pt art-bottom → cap-top (≈ 4 pt under a 75 canvas) |
| 37 | Apps | top layout | pill bottom + 28 → content | panel top 235: tabs at +20.5, first icon at +80 |
| 38 | Apps | category open | title text + 140 x 130 grid | tabs hide; category token in the pill; grid from panel top + 20, same pitch, panel height fixed |
| 39 | Apps | open animation | opacity + scale 1.04→1 full-screen | (not in refs) animate the pill/panel like Spotlight |
