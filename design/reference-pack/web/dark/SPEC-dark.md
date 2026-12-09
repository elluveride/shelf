# SPEC-dark.md: Dark Mode surfaces + volume/brightness HUD (macOS 27 Golden Gate, Tahoe fallback)

Tags: **[V-img]** = measured or seen in a saved image in this folder (Pillow/numpy in WSL; scripts in `%LOCALAPPDATA%\hermes\cache\scratch\{mc3,mc4,cc2b,hud1,hud2,hud3}.py`). **[V-src]** = stated by a cited article or post (see SOURCES.txt). **[INF]** = my inference or estimate.
Units are points (pt) unless marked px. Colours come from compressed video/JPEG, so treat them as about ±6/255.

## Coverage

| # | Surface | Dark found? | Best file | OS |
|---|---|---|---|---|
| 1 | Mission Control Spaces bar | YES | mission-control-dark-reddit-1xgbdfq-gg272.png, mission-control-dark-yt-oEHdjTj-gg270.png | 27.2 / 27.0 |
| 2 | Control Center | YES | control-center-dark-yt-brandonbutch-gg.png (+ light A/B); control-center-dark-ars-tahoe.jpeg | 27 beta 1 / 26.0 |
| 3 | Cmd-Tab | **NO** (light only) | cmd-tab-light-reddit-1sb8jgy-tahoe.png; local light GG: ../27/27-Golden-Gate-Finder-App-Switcher.png | 26.x |
| 4 | Volume/brightness HUD | Tahoe: 3 shots, appearance unverified; 27.2: one Dark shot | volume-hud-modeunk-ars-tahoe.jpeg, brightness-hud-modeunk-ars-tahoe.jpeg, volume-hud-modeunk-6c-tahoe.png, volume-hud-dark-mr-aaronp-gg272.jpg | 26.0 / 27.2 |
| 5 | Notification banner / Notification Center | **NO** dark image found | text evidence only (below) | n/a |
| 6 | Dock menu / Finder context menu | **NO** dark image; Light Clear Dock menu only | dock-menu-light-reddit-1rmi5ps-tahoe2631.png; dark menu-bar menus exist locally in ../27/27-Golden-Gate-Apperance-Dark-*.png | 26.3.1 |

---

## 1. Mission Control, Dark Mode

**Answer: in Dark Mode the Spaces bar is a dark band, not a light frost. Labels are white.** [V-img, two independent GG images]

Measured at 2.0 px/pt (both dark images are native 3024-px captures):

| | 27.0 Dark (oEHdjTj) | 27.2 Dark (reddit) | 27 Light (512px `../08-mission-control-spaces-bar.png`, 2816 px @2x) |
|---|---|---|---|
| Band bottom edge | y = 188 pt [V-img] | y = 160.5 pt [V-img] | y = 170 pt [V-img] |
| Band effect vs wallpaper just below the edge | luminance ×0.76–0.86 (e.g. 178,153,140 → 140,115,105) [V-img] | ×0.79–0.83 (170,151,142 → 138,118,112) [V-img] | ×1.47–1.50 (132,111,90 → 190,164,138) [V-img] |
| Equivalent overlay | black ≈ 18–24 % over blurred wallpaper; slightly cooler on blue areas [INF from the ratios] | same | white ≈ 30–37 %, warmer/more saturated [INF] |
| Edge treatment | hard straight edge across the full width, no visible rim line [V-img] | same | same |
| Label colour | #FEFAFB ≈ white [V-img] | #FFFFFF [V-img] | #000000 [V-img] |
| Label text rows | 21 px high = 10.5 pt cap+descender, so a ≈12 pt font [INF] | 21 px [V-img] | 21 px [V-img] |
| Thumbnail | 138 × 90 pt [V-img] | 138.5 × ~88 pt [V-img] | ~144 × 90 pt [V-img ±2] |
| Thumb pitch / gap | 170 pt / 32 pt [V-img] | 170 pt / 32 pt [V-img] | ~176 pt / 32 pt [V-img ±2] |
| Thumb top | 70 pt | ~43 pt | ~52 pt [V-img] |

Layout rules that hold in all three [V-img]:
- Thumbnail height is 90 pt; thumbnail width = 90 × the screen's aspect ratio (1512/982 → 138; 1408/881 → 144) [INF, fits all three].
- Gap between thumbnails is 32 pt. The row is centred horizontally.
- Label centre sits 13 pt below the thumbnail's bottom edge.
- **Band bottom sits 28 pt below the thumbnail's bottom edge** (188 = 70+90+28; 170 = 52+90+28; 160.5 ≈ 43+88+28).
- The thumb-top offset differs between captures (43–70 pt). The 27.0 video is titled "Mission Control Bugs", and a Reddit user said the 27.0 bar "doesn't even fit the screen by a couple pixels on top" [V-src]. **Use ≈43–52 pt as the normal top offset** [INF].
- Selected Space: accent-blue outline round the thumbnail, measured #348BFA (≈ system blue), about 3 pt wide [V-img; width ±1 pt].
- "+" (add Space) at the far right, x ≈ screen width − 26 pt, vertically centred on the thumbnails. Colour #E0E0E2 in dark [V-img].
- An empty Space shows a centred "No Available Windows" capsule, about 170 × 28 pt. **Even in Dark Mode it is light**: median fill #A9A5AA over the blurred wallpaper, black text [V-img, 27.0].

## 2. Control Center, Dark Mode

GG beta 1, scale ≈2.17 px/pt [V-img derived]. The layout is identical in Light and Dark: floating tiles, no backing panel [V-img].

| Element | Dark | Light (same video) |
|---|---|---|
| Tile fill (Wi-Fi pill, blank area) | #2B2B39 over wallpaper #11101A–#14141F, i.e. about **+25 luminance ≈ white 10 % over the blurred wallpaper** [V-img/INF] | #6C5D56 over wallpaper #52443F/#796B66, i.e. close to the local wallpaper average (near-clear) [V-img] |
| 2nd tile / Display tile fill | #2E3143 / #282E48 [V-img] | #81736E / #97908D [V-img] |
| Primary label ("Wi-Fi") | #E1E0EA ≈ white 88 % [V-img] | #EEE3DE ≈ white [V-img] |
| Secondary label ("bban-5G") | #BBB9C5 ≈ white 72 % [V-img] | ≈ white [V-img] |
| Active icon disc | #FFFFFF [V-img] | #FFFFFF |
| Slider fill / unfilled track | #FDFFFF / #525973 (≈ white 25 % over tile) [V-img] | #FFFEFB / #B0A49E |
| Slider thickness | ≈8 px = 3.7 pt [V-img] | same |
| "Edit Controls" pill | #353F5B [V-img] | #9F9A97 |
| Tile size check | Wi-Fi pill ≈140 × 63 pt, row pitch ≈75.5 pt (matches the 512px GG library; used to calibrate scale) [V-img] | same |

- CC labels are white in both modes. Dark Mode only darkens the glass: it adds roughly 10 % white over a dark wallpaper instead of staying neutral [V-img/INF].
- Tahoe 26.0 Dark vs Light (Ars, same desktop, 2.0 px/pt): tiles look almost the same in both modes. Both use a blue-tinted glass with white text. The Display/Sound modules use the same styling as the HUD below [V-img, visual only].

## 3. Cmd-Tab switcher: no Dark Mode image found

- Only Light: Tahoe (reddit, "NEW") shows a light grey panel. The selected app gets a thin rim/outline round its icon plus a bold dark name label underneath. The old semi-transparent tile behind the selected icon is gone [V-img; V-src: the poster complains about exactly this].
- Dark spec, untested: same geometry as the local light GG `27-Golden-Gate-Finder-App-Switcher.png`, with the panel filled like the dark CC tiles (blurred backdrop + ~10 % white, or black ~20 % like the MC band) and a white name label [INF].

## 4. Volume / brightness HUD

### 4a. macOS 26 Tahoe → 27.0/27.1 design ("title + slider" capsule)
Sources: Ars volume and brightness at ~2.06 px/pt; Six Colors at ~3.9 px/pt. The two measurements agree within 1–2 pt.

**Position**
- It appears **below the menu bar, horizontally centred on its menu-bar item** [V-img: capsule centre = Sound item centre to the pixel (421.5 px) in Ars; 682 vs 674 px in 6c]. MacRumors also says it appears under the matching menu-bar icon (stated for 27.2; observed on 26.0 as well) [V-src].
- Volume centres on the Sound menu-bar item. Brightness has no dedicated item, so **a temporary "Display" glyph in a highlight pill replaces the Control Center glyph's spot** and the HUD centres under that [V-img: brightness shot shows a display glyph at the CC position; capsule centre 853.5 px = pill centre].
- While the HUD is visible, the source item gets a **highlight pill**: white ≈ 55 % over the menu bar (Ars #A7BED2 over sky; 6c #8E8E8E over black), about 31.5–33.5 pt wide [V-img].
- Vertical: top edge 48 pt below the screen top on a notched MBA (37 pt menu bar), so the gap is ≈ 11 pt [V-img for 48 pt; INF for the 37 pt bar]. On a 24 pt menu bar, expect top ≈ 35 pt [INF].
- If the item is near the right edge, the capsule would hit the screen edge. Clamp it about 8 pt inside the screen [INF; untested].

**Shape**
- Size **292 × 63 pt** [V-img: 583 × 126 px @2.06; 6c 294 × 64.6 pt].
- Corner radius **≈ 24 pt** (rounded rectangle, not a full capsule; the straight vertical segment is visible) [V-img: corner profile fits r ≈ 46–48 px].
- 1 px bright rim highlight round the edge (lum ~158 vs 77 outside, brightest top-left), plus a soft drop shadow [V-img].
- Fill: blurred backdrop plus a small amount of white. Over pure black it reads #2D2D2D (white ≈ 18 %). Over mid-tone earth it is +30 luminance. Over a bright sky it is slightly darker than the sky (lum 114 vs 121) [V-img]. So: **blur + about 15–18 % white + slight dimming of bright backdrops** [INF]. Appearance is unverified for all three Tahoe shots. Tahoe CC glass looks almost the same in Light and Dark (see §2), so use the same recipe in both modes and reuse the CC tile tint for Dark [INF].

**Contents** (offsets from the capsule's top-left corner, in pt) [V-img, Ars @2.06]
- **Title**: device name, e.g. "MacBook Air Speakers" / "Studio Display Speakers", or "Display" for brightness. Starts at x = 17 pt; text spans y = 13.5–24.5 pt (cap+descender ≈ 11 pt, so ~13 pt semibold [INF]). Colour #E9F1F9 ≈ white 92 %.
- **Left icon**: speaker without waves (7 × 10 pt) at x = 16 pt; brightness uses a small sun (≈ 11 × 11 pt) at x = 14 pt. Vertically centred on the track, at y ≈ 39 pt.
- **Track**: from x ≈ 32 pt to x ≈ 253 pt (right inset ≈ 39 pt), so ≈ 221 pt long. Thickness **4 pt** (174–181 px), fully rounded ends, centre y ≈ 40 pt.
- **Fill**: white (#FEFEFE), from the track start to the level. **Unfilled track**: white ≈ 12 % over the fill colour (#6F879B on the bluish fill).
- **Right icon**: speaker with three waves (16 × 11 pt), or a large sun for brightness, at x ≈ 258 pt.
- **Step dots**: a row of **17 dots = 16 steps**, 1–1.5 pt diameter, pitch 13.2 pt, y ≈ 46 pt (6 pt below the track centre), from x ≈ 35 pt to x ≈ 248 pt. Colour about white 30 % [V-img]. The fill end lands on a dot: 5/16 in the volume shot (0.316 measured) and 7/16 in the brightness shot (0.44 measured) [V-img].
- **Levels**: 16 steps per key press (macOS standard). Shift+Option+key gives quarter steps [INF; standard macOS behaviour, not verified here].

### 4b. macOS 27.2+ design (segmented)
Sources: MacRumors / @aaronp613 Dark image at ≈3.95 px/pt (INF scale); WilliApple camera frame used for layout only. MacRumors says this design began in 27.2 beta 2 and 27.2 shipped 26 Oct 2026 [V-src].
- Still a glass rounded rectangle, same footprint: **≈ 294 × 62 pt** (aspect ratio 4.72 vs Tahoe's 4.63) [V-img ratio; INF absolute size].
- **No title row. One larger icon on the left; no right icon** [V-img + V-src].
- Icon: speaker with waves, ≈ 28 × 16 pt, at x ≈ 19 pt, vertically centred [V-img/INF].
- **Segmented bar: 16 segments**, vertically centred (bar centre = capsule centre). Runs x ≈ 60 pt to x ≈ 264 pt (≈ 204 pt long; right inset ≈ 30 pt). Segment pitch ≈ 12.7 pt with ≈ 1 pt gaps; bar height ≈ 3.3 pt [V-img; pt values INF scale]. Filled segments are white #FEFEFE; unfilled ones about white 20 % (lum 100 on a 72 background). Example level: 7/16 [V-img].
- Position: centred under the matching menu-bar icon (capsule centre 1027 px vs Sound pill centre 1026 px), with a ≈ 12 pt gap below the menu bar [V-img centre; INF gap]. The Sound item again gets a highlight pill [V-img].
- **Dark Mode** fill: about +37 luminance over a dark backdrop (72 vs 35), i.e. white ≈ 12–17 % over a blurred backdrop, with a soft rim and a darker drop shadow [V-img]. **Light-ish** (camera shot over blue sky): pale frosted glass with a bright rim and a dark speaker glyph [V-img visual].
- CC sliders did not change in 27.2. The HUD only appears when the volume/brightness keys are used [V-src].
- Animation (fade/scale) not measured [INF: use a ~0.2 s fade, ~1.5 s hold].

## 5. Notification banner / Notification Center, Dark: no image found
- Ars (Tahoe): notifications and pop-ups use a "less translucent glass style" than iOS [V-src]. The local light GG banner/NC images are `../27/27-Golden-Gate-Finder-Eject-Warning.png` and `../09-notification-center-open.png`.
- Reddit 27 beta (Aug 2026): in macOS 27 Dark Mode, "menu bar menus, contextual menus and pop-up windows" plus notifications lost macOS 26's dark tint and look "almost transparent". The Liquid Glass slider adds blur/darkness; one commenter says the slider does make menus darker [V-src, user reports, disputed].
- Spec to use until a real capture exists: banner/NC cards = blurred backdrop + black ≈ 20 % (same as the MC dark band), primary text white, secondary white ≈ 70 %, corner radius as in the light GG captures [INF].

## 6. Dock right-click menu / Finder context menu, Dark: no image found
- Only a Light, Clear-glass Dock menu (Tahoe 26.3.1). The menu is almost fully transparent: dark text straight over the backdrop, hairline separators, no visible panel at the Clear setting [V-img].
- Dark-mode menu material: use the local dark menu-bar menus in `../27/27-Golden-Gate-Apperance-Dark-*.png` (Notes app menu, @2x) for fill, text and highlight. Context and Dock menus share the same NSMenu material [INF]. In 27, expect those dark menus to be lighter and clearer than Tahoe's [V-src, Reddit report].

## Still missing
- Real Dark Mode captures of Cmd-Tab, notification banner, Notification Center, and the Dock/Finder context menus (GG or Tahoe).
- A Tahoe/27.0 HUD capture with verified Light vs Dark appearance (the Ars and 6c shots don't show which mode was on).
- A pixel-exact capture of the 27.2 HUD. The only Dark one is an upscaled JPEG, so its pt sizes rest on the INF scale.
