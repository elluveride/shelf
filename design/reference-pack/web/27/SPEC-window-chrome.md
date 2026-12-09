# Golden Gate window chrome: measured spec

Measured Dec 2 2026 from the 512 Pixels macOS 27 PNGs in this folder. They are clean @2x captures, so 1 pt = 2 px.
Window crops are macOS "window + shadow" captures: the transparent margin is 112 px left/right, 76 px top and 148 px bottom, and the shadow is in the alpha channel over a pure black RGB, so its alpha can be read exactly.

Sources:
- Active, light: -Settings-Appearance, -Finder-Home-Folder, -Applications, -Chess (toolbar windows); -TextEdit, -Force-Quit, -Finder-Connect-to-Server, -System-Information (plain title bar).
- Active, dark: -Clock, -Calculator.
- Inactive (System Settings behind Notes): -Apperance-Light-Blue and -Apperance-Dark-Blue (full screen).
- Hover: the 512pixels.net beta 6 article images (goldengate-window-controls*.jpg, tahoe-goldengate-window-control-compare.jpg, golden-gate-control-animation.gif). They were downloaded to the scratch dir for measurement only and are not stored here. They are @2x JPEGs. Their non-hover lights match the PNGs to within ±2/255, so the library shows the final beta-6 "glass" stoplights.

Scripts are in `%LOCALAPPDATA%\hermes\cache\scratch\wc\` (an.py, states.py, ring.py, dark.py, hover.py, title.py, inact.py, gif2.py).

---

## 1. Traffic-light geometry

| | measured px @2x | **pt** | tokens now | change |
|---|---|---|---|---|
| Diameter | 28 (disc rows/cols exactly 28, anti-aliased edge at r = 14.0) | **14** | `trafficLight.diameter` 12 | → **14** |
| Centre-to-centre spacing | 46 (every window, light/dark/inactive) | **23** (9 pt gap) | `spacing` 20 | → **23** |
| Plain title bar, first centre (x, y) from the window's outer edge | (32, 32) | **(16, 16)**, so the disc edge is inset 9 pt | `firstCenterX` 13, `centerY` 13 | → **16, 16** |
| Unified toolbar window, first centre | (52, 52) | **(26, 26)**, disc edge inset 19 pt | `toolbarFirstCenterX` 22.5, `toolbarCenterY` 22.5 | → **26, 26** |
| Plain title-bar height | the divider row sits at y = 64 px (-Connect-to-Server) | **32** (+ 0.5 pt hairline) | `titleBandPlain` 28 | → **32** |
| Toolbar band height | lights and toolbar controls are centred at 26 pt (Finder back/forward capsule runs from y = 8.5 to 43 pt) | **52** | `titleBandToolbar` 45 | → **52** |

The x and y insets are equal in both styles: each light sits at the centre of a square corner cell (32 × 32 pt or 52 × 52 pt).
Dark mode has the same geometry (Clock and Calculator: centre (52, 52) px, 46 px pitch, 28 px disc).

## 2. Traffic-light colours and structure

Every light is a 14 pt disc with no outer stroke. Its "glass" look comes from three things:
- a vertical body gradient,
- an angle-dependent 0.5 to 1 pt edge treatment that differs by mode,
- in light mode only, a faint coloured glow below the disc.

Angles below are measured from the light's centre: 0° = right, 90° = up. "r13–14" is the outermost 0.5 pt ring and "r12–13" the next one in (px).

### 2a. Active, light mode (Settings / TextEdit / Finder, title band #FFFFFF or #ECECEC behind)
Vertical profile at the centre column (rows dy = −12…+11 px):

| | top (dy −12…−5) | centre (dy 0) | bottom (dy +7…+11) | side rim (outer ring at 0°/180°) | top edge row | bottom edge row |
|---|---|---|---|---|---|---|
| Close | **#FE6F65** (254,111,101) | #F87C74 (248,124,116) | **#F38B83** (243,139,131) | **#C51010** (197,16,16) | (247,106,97) | (236,125,118) |
| Minimize | **#FBBA29** (251,186,41) | #FDC836 (253,200,54) | **#FDD243** (253,210,67) | **#A11710** (161,23,16) | (238,171,41) | (240,193,62) |
| Zoom | **#60CE2A** (96,206,42) | #81D45A (129,212,90) | **#98DA78** (152,218,120) | **#105B10** (16,91,16) | (89,195,38) | (136,202,104) |

- **Body:** a linear vertical gradient. The top ~40 % is flat and most saturated. The colour then ramps from about dy −5 px to +6 px into a lighter, desaturated bottom: the inner "bottom glow" (for zoom, G stays at 206–218 while R/B rise by 55–80). Horizontally the body is flat, about 3/255 darker toward the sides.
- **Rim:** a 1 px (0.5 pt) dark, saturated stroke that only shows at the sides. It is strongest at 0°/180° and still visible at ±30° (close: (221,83,78) at 30°). By ±60° it is gone, and at the top and bottom the edge pixel is just the body colour. Model: a stroke in the dark shade of the hue whose alpha follows ≈ |cos θ|^2.
- **Glow:** a soft coloured drop-glow in the light's own hue, offset downward.
  - Below the disc: about 14 % at the edge, 10 % at +1.5 pt, 3 % at +2.5 pt, gone at +3 pt.
  - At the sides: about 14 % at +0.25 pt, gone by +2 pt.
  - Above: about 4 % in the first px only.
  - Approximate shadow: colour = top body colour, α 0.30, blur σ ≈ 1 pt, y +0.75 pt.
- **No top highlight is visible in light mode.** The "top/bottom highlights" the 512 Pixels article mentions are a dark-mode feature (2b).

### 2b. Active, dark mode (-Clock and -Calculator; identical to the article's dark hover shot apart from glyphs)

| | body top (dy −11) | darkest band (dy −5) | bottom (dy +6…+11) | top arc r12–13 / r13–14 (at 90°) | bottom arc r12–13 / r13–14 (at 270°) | side edge (0°) |
|---|---|---|---|---|---|---|
| Close | #F9665C (249,102,92) | **#F45145** (244,81,69) | **#EF6862** (239,104,98) | **#FFA096** (255,160,150) / #DEAFA6 | **#FF9D96** (255,157,150) / #DEACA4 | (212,80,72) = plain AA |
| Minimize | **#FAB400** (250,180,0) | #FCB300 (252,179,0) | **#FECE32** (254,206,50) | **#FFE049** (255,224,73) / #F5F46B | **#FFF55A** (255,245,90) / #F5F47B | (220,166,4) |
| Zoom | (74,197,35) | **#00BC00** (0,188,0) | **#50C33B** (80,195,59) | **#83F468** (131,244,104) / #AEF48E | **#7EF169** (126,241,105) / #A5F48B | (24,166,4) |

- **Body:** a saturated base that is darkest just above centre, with a lighter "bottom glow" in the lower half (warmer and less saturated). The centre row also brightens a little toward the middle (close: sides (243,81,70) → centre (243,92,83)), so the glow is radial, centred about 2.5 pt below the middle with a radius of about 6 pt.
- **Highlights:** 1 pt (2 px) bright specular arcs at the top and bottom. Each is brightest at the pole, still strong at ±30° from the pole and gone by ±60° (close: 90° (255,160,150), 60° (254,127,119), 30° (251,106,97) ≈ body). The bottom arc is as bright as the top one, which is the "oval" look 512 Pixels criticised.
- **No dark side rim and no outer glow.** Pixels outside the disc are just the title-bar colour (+0.5 px of anti-aliasing).
- Dark active lights are clearly more saturated than light-mode ones: minimize B = 0 instead of 41, zoom R = 0 instead of 96.

### 2c. Inactive window (same for all three lights; no glow)

| | body (top → centre → bottom) | edge treatment | backdrop |
|---|---|---|---|
| Light | **#EBEBEE** (235,235,238) → #E9E9EC (233,233,236) → #EBECEE (235,236,238) | **side rim #AFB0B4** (175,176,180) at 0°/180°, fading by ±60°; inner ring at 0° (201,202,205); top edge (227,227,230), bottom edge (224,224,227) | #F2F2F2 sidebar |
| Dark | **#535353** (83,83,83) top → **#4A4949** (74,73,73) bottom (top is lighter, the reverse of active) | **top arc #A2A2A2** (162) outer / #868585 (134) inner; **bottom arc #9A9A9A** (154) / #7D7C7C (124); sides (73,73,73) with no rim | #2B2A2A |

- Light inactive behaves like a neutral, slightly blue-grey glass disc with the same side rim as active, at about 28 % black.
- Dark inactive keeps the 1 pt top and bottom highlights. 512 Pixels: "background windows should drop the highlights"; in the final build they don't.

### 2d. Disabled light in an active window
- **Light** (-Force-Quit minimize): body **#F4F4F7** (244,244,247); side rim #B4B5B9 (180,181,185) on the outer ring and (207,208,211) on the inner one; top and bottom edges (235,236,238) and (233,233,236). There is no glow.
- **Dark** (-Calculator zoom): the same as dark inactive (body (82,80,79) → (72,71,70), top arc (180,180,180), bottom arc (173,173,173)).
- The current code paints disabled lights in the flat inactive colour. Light mode should use the lighter #F4F4F7 variant.

### 2e. Hover (the pointer is anywhere over the group)
- All three lights show their glyphs together. The fills do not change: hover body colours equal the non-hover ones to ±3/255 in both modes.
- The light under the pointer grows to about **1.18×** (28 → 33–35 px, i.e. 14 → about 16.5 pt) over about 130 ms and shrinks back over about 100 ms (Jeff Nadeau GIF, 30–40 ms frames). A press was not captured.
- Glyph colours, measured as the darkest core (they are opaque dark shades, not black at some alpha):

| glyph | light mode | dark mode | shape (px @2x → pt) |
|---|---|---|---|
| Close × | **#A30302** (163,3,2) | **#8D0101** (141,1,1) | two diagonals. The ink box is 14 × 14 px = **7 pt** square, the stroke is about 3 px = **1.5 pt** with round caps, and the line endpoints are at ±2.95 pt (`g = 0.21·d` at d = 14) |
| Minimize − | **#C14702** (193,71,2) | **#A73B00** (167,59,0) | horizontal capsule, 16 × 4 px = **8 × 2 pt** (endpoints ±3 pt, 2 pt round-cap stroke) |
| Zoom (window-management menu in GG) | **#358702** (53,135,2) | **#2D7200** (45,114,0) | two filled right triangles, square corners at (−2.75, −2.75) and (+2.75, +2.75) pt with 4 pt legs: TL triangle (−2.75,−2.75), (1.25,−2.75), (−2.75,1.25); BR mirrored. They are separated by a 1 pt diagonal gap |

## 3. Window corner radius
- The circle fit is the same on all 11 crops (toolbar, plain, small dialog, light and dark): **r = 30.2 px = 15.1 pt**, residual 0.10 px, and the bottom-right corner matches the top-left (30.22 px).
- Dark crops fit 29.5 px when the near-opaque outline is counted as part of the window, which is consistent.
- There is no measurable squircle continuation; a circular 15 pt arc fits to 0.1 px.
- Token `shape.windowRadius` 13 → **15**. This also feeds kwin/shelf-glass `WindowRadius` and the GTK `border-radius`.

## 4. Title bar
- **Background:**
  - Light: plain title bars are **#FFFFFF**, the same as the content (TextEdit, Force Quit, Connect to Server, System Information right pane). The current `window.background.light` #F5F5F5 is too grey for the title band.
  - Dark: Clock's toolbar band is #1E1E1E (30) and System Settings/Notes chrome is #2A2A2A–#2E2E2E (42–46), so the dark title band value is unconfirmed. No dark plain dialog exists in the pack.
- **Title text:**
  - Font: **SF Pro Text Semibold 13 pt**. Ink widths matched with the local SF-Pro-Text-Semibold.otf: "Force Quit Applications" 299 px vs 298.5, "Connect to Server" 232 vs 231.2, "Here's to the Crazy Ones" 319 vs 319.2. The next best (Display Semibold 14.5) is off by 1.5–2.5 px.
  - Active colour (light): **#595959** (89,89,89), about black at 65 %. The current code uses `label.primary` (black 0.85 = #262626), which is too dark.
  - Inactive colour (light): about #BEBEBE (black about 25 %), so `label.tertiary` is correct. Dark inactive is about white 0.33 (measured on a toolbar title).
  - **Left-aligned, not centred.** The ink starts at **x = 84.5 pt** (169–170 px) in every plain window, whatever the window width (Force Quit is 370 pt wide, TextEdit 586 pt). That is 15 pt after the zoom light's right edge (69 pt). With a proxy icon (TextEdit), the icon sits at 84 pt and the text at 103 pt.
  - Vertical: the cap-height centre is at 16.25 pt, the same line as the light centres (cap top 11.5 pt, baseline 21 pt).
- **Unified toolbar titles** (drawn by the app, for reference only): Finder's "shackett" fits SF Pro Text Bold 14 pt at #4D4D4D; Settings' "Appearance" fits about 15 pt Bold, black. Both start at about 251 pt / 240 pt, after the navigation capsule.
- **Divider ("hard" title-bar divider):**
  - Measured in -Finder-Connect-to-Server: a **1 px = 0.5 pt** line at y = 32.0–32.5 pt. It spans the full window width, edge to edge, with no inset.
  - Colour: **(229,229,229) on #FFFFFF = black α 0.10**, which matches `separator.light`. The divider is solid, with no gradient or shadow below it.
  - Plain dialogs that have no separate content region (Force Quit, TextEdit, System Information) show none. A server-side decoration can't know which case applies, so draw the hairline at the bottom of the title band.
  - The dark divider was not measured. Use `separator.dark` until a dark ref turns up.
  - Toolbar windows (Finder, Settings) show no divider under the toolbar.

## 5. Window outline (hairline at the window edge)
- **Light:**
  - A **1 px (0.5 pt) black stroke at α 0.22**, drawn *outside* the opaque body. Measured as the total alpha minus the shadow alpha: top 0.223, sides 0.226, bottom 0.216.
  - There is no inner highlight.
  - Inactive windows (composited over the wallpaper) give about 0.20.
- **Dark:**
  - A **1 px black stroke at α about 0.93**, outside the body (total alpha 0.937–0.953).
  - Inside it there is a **2 px (1 pt) inner highlight of white at α 0.09–0.10** (Clock 53 on 30, Calculator 62 on 41, Settings 59 on 42) that runs all round the window: top, sides and bottom.
- Now: a single `BorderOutline` of `separator` (black 0.10 light / white 0.10 dark) at width `outlinePx` 0.5. That is too faint in light mode, and dark mode has neither the black outer line nor a 1 pt highlight.

## 6. Window shadow
Read from the PNG alpha (black RGB). The distance d is measured from the window body edge, and the 0.5 pt outline pixel at d = 0 is excluded.

| d (px @2x) | active light: below / side / above | active dark: below / side / above |
|---|---|---|
| 1–2 | 0.32 / 0.19 / 0.067 | 0.57 / 0.35 / 0.137 |
| 10 | 0.294 / 0.16 / 0.047 | 0.518 / 0.278 / 0.086 |
| 20 | 0.259 / 0.122 / 0.03 | 0.459 / 0.214 / 0.055 |
| 40 | 0.180 / 0.060 / 0.012 | 0.322 / 0.108 / 0.020 |
| 60 | 0.108 / 0.024 / 0.004 | 0.188 / 0.043 / 0.008 |
| 80 | 0.053 / 0.008 / 0 | 0.094 / 0.012 / – |
| 100 | 0.020 / 0.002 | 0.035 / 0.002 |
| 120 | 0.008 | 0.012 |
| extent (α > 0) | ≈ 140 px below, 104 sides, 64 above | the same |

- **Active fit (one Gaussian, which fits all 4 sides to within ±2 px of σ):**
  - Black, **α 0.40 (light) / 0.70 (dark)**, **σ ≈ 38.5 px = 19.25 pt** (CSS blur 2σ ≈ 38.5 pt), **offset y = +35 px = +17.5 pt**, x = 0. The fit was checked on the side (σ from d = 20/40/60/80: 38.4/38.5/38.6/39) and below/above (oy 34–37 px from each sample).
  - Darkest alpha just outside the edge: light 0.32 below, 0.19 at the sides, 0.067 above; dark ×1.75.
  - Visible extent: about 70 pt below, 52 pt at the sides, 32 pt above.
- **Inactive:**
  - These figures come from the wallpaper composites in -Apperance-Light/Dark-Blue. They are ratios against the unshadowed wallpaper at a 35–45 px distance, so expect about ±0.02 error.
  - Light, side: 0.11–0.12 at d = 1, 0.055 at 10, 0.023–0.03 at 18, about 0 by 35 px.
  - Light, top: about 0.03 in the first 5 px.
  - Fit: black **α ≈ 0.23 (light) / ≈ 0.45 (dark)**, **σ ≈ 14–15 px ≈ 7–7.5 pt**, **y ≈ +6.5 pt**, visible extent about 18 pt.
  - So inactive windows lose roughly 2/3 of the blur and about 40 % of the alpha.
  - Dark inactive, side: 0.225 at d = 1, 0.115 at 10, 0.053 at 20.

**Current code vs measured:**
- `shadow.active` {y 22, blur 70, a 0.35} and `shadow.inactive` {y 8, blur 30, a 0.18}.
- `renderShadow()` calls `blurAlpha(img, blur/2)`, which runs 3 box passes of radius `round(radius/3)`. That gives **σ ≈ blur/6**, not blur/2 as the comment claims: active σ ≈ 12.5 pt, inactive σ ≈ 5.5 pt.
- So the current active shadow is too tight (12.5 vs 19.25 pt), too far down (22 vs 17.5 pt) and too light (0.35 vs 0.40, and dark mode needs 0.70).
- Dark mode uses the same shadow as light; it should have its own alpha.
- Padding `ceil(blur+|y|)` must cover at least 3σ + |y| ≈ 76 pt (active).

---

## 7. Concrete changes (tokens.json, then gen-tokens.py and shelfdecoration.cpp)

```
metrics.titleBandPlain                 28    -> 32
metrics.titleBandToolbar               45    -> 52
metrics.trafficLight.diameter          12    -> 14
metrics.trafficLight.spacing           20    -> 23
metrics.trafficLight.firstCenterX      13    -> 16
metrics.trafficLight.centerY           13    -> 16
metrics.trafficLight.toolbarFirstCenterX 22.5 -> 26
metrics.trafficLight.toolbarCenterY    22.5  -> 26
metrics.trafficLight.hoverScale        (new) 1.18   (pointed light only; ~130 ms in / 100 ms out)
metrics.titleText (new)                {x: 84, size: 13, weight: semibold, align: left, centerY: 16}
shape.windowRadius                     13    -> 15
color.titlebar (new)                   {light: #FFFFFF, dark: #1E1E1E (unconfirmed)}   [or window.background.light #F5F5F5 -> #FFFFFF]
color.titleText (new)                  {active: {light: rgba(0,0,0,0.65) = #595959, dark: label.secondary-ish (unmeasured)},
                                        inactive: label.tertiary (unchanged)}
color.titlebarDivider                  use separator (light black 0.10 = measured); draw 0.5 pt at y = titleBand
color.windowOutline (new)              {light: rgba(0,0,0,0.22) 0.5pt outside,
                                        dark: rgba(0,0,0,0.93) 0.5pt outside + inner rgba(255,255,255,0.09) 1pt}
                                        (was: separator 0.10 for both)
shadow.active   {x0 y22 blur70 a0.35 outline0.5} -> {x0, y17.5, sigma19.25 (blur 38.5 CSS), a {light 0.40, dark 0.70}}
shadow.inactive {x0 y8  blur30 a0.18 outline0.5} -> {x0, y6.5,  sigma7.25  (blur 14.5 CSS), a {light 0.23, dark 0.45}}
   (if blurAlpha is kept as is, i.e. sigma ~= blur/6, the equivalent token values are blur 114 / 42)
color.traffic.* : flat fills -> glass gradient stops
  close.light    {top #FE6F65, bottom #F38B83, rim #C51010, glow rgba(254,111,101,0.30)}   (was #FF5F57)
  minimize.light {top #FBBA29, bottom #FDD243, rim #A11710, glow rgba(251,186,41,0.30)}    (was #FEBC2E)
  zoom.light     {top #60CE2A, bottom #98DA78, rim #105B10, glow rgba(96,206,42,0.30)}     (was #28C840)
  close.dark     {top #F9665C, mid #F45145, bottom #EF6862, arcTop #FFA096, arcBottom #FF9D96}
  minimize.dark  {top #FAB400, bottom #FECE32, arcTop #FFE049, arcBottom #FFF55A}
  zoom.dark      {top #00BC00, bottom #50C33B, arcTop #83F468, arcBottom #7EF169}
  inactive.light {top #EBEBEE, mid #E9E9EC, bottom #EBECEE, rim #AFB0B4}                  (was #DCDCDC)
  inactive.dark  {top #535353, bottom #4A4949, arcTop #A2A2A2, arcBottom #9A9A9A}         (was #4A4A4A)
  disabled.light (new) {fill #F4F4F7, rim #B4B5B9};  disabled.dark = inactive.dark
  glyph (new)    {close {light #A30302, dark #8D0101}, minimize {light #C14702, dark #A73B00},
                  zoom {light #358702, dark #2D7200}}
  (keep a flat "base" per light = the light-mode mid colour for the KDE colour scheme's neg/neu/pos)
```

Code consequences (shelfdecoration.cpp; for the implementer, not done here):
1. `Button::paint`:
   - Use `*_dark` tokens in dark mode; today it always uses `traffic_*_light`.
   - Replace the flat fill and the 0.5 px black 12 % pen with: a linear-gradient body, plus the light-mode side rim (stroke alpha ∝ cos²θ, or a horizontal linear gradient on the pen) and glow, or the dark-mode top and bottom 1 pt arc strokes (alpha ∝ sin²θ).
   - Draw disabled lights with the disabled colours.
   - Glyphs: stroke 1.5 pt (× and −, the − with 2 pt round caps), glyph colours from the tokens instead of black 0.55, and zoom triangles at corners ±0.196·d.
   - Scale the hovered light by 1.18.
2. `Decoration::paint`:
   - Title: left-aligned at x = 84 (`Qt::AlignLeft|AlignVCenter`, rect from 84 to the right edge minus 84), colour #595959 in light active.
   - Use the token text family (SF Pro Text) instead of `settings()->font()`.
   - Fill the band with the titlebar colour.
   - Draw the 0.5 pt `separator` line at y = titleBand − 0.5 … titleBand.
3. Outline:
   - Draw the outer hairline (black 0.22 in light, 0.93 in dark) into the shadow texture as a ring hugging the window edge (the window area is already DestinationOut-punched).
   - Use `BorderOutline` only for the dark inner 1 pt white 0.09 highlight.
4. `renderShadow`: derive the box radius from σ (`w = sqrt(4σ²+1)`, `r = (w−1)/2`), cache light and dark separately, and set padding ≥ 3σ + |y|.
