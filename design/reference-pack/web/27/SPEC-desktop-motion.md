# macOS 27 desktop (menus, Control Center, Notification Center, HUD, windows, sheets, Dock): motion and shading, measured

Recordings, measured frame by frame (Dec 2026) with tools/dev/rec-motion.py; files in `~/.cache/shelf-dev/{motion4,parity}/video`,
side-by-side strips in `~/.cache/shelf-dev/parity/final` on the owner's PC:
- A: YouTube Bg3CEMBdow0 (27.0 release, 1080p60).
- B: YouTube TtCrbpdhMZU (27.2 release, 1080p60).
- C: YouTube VhNhgBcpykk (a beta of June 2026, 1080p60).
- D: YouTube MCEChzNwwEk (version not known, 30 fps).

One frame is 17 ms (D: 33 ms). Springs are given as response / damping. Shelf's side: tools/dev/motion-check.py at 200 Hz, nested session.
No recording shows an animation being interrupted, so Apple's behaviour there is unknown; Shelf turns round from where it is.

## 1. Windows
- Open (A 1128.18 s, 538.25 s): opaque within about 3 frames; grows from slightly too small to 0.3 % too large and settles, about 250 ms
  in all. The start scale is hidden in the fade: the first readable frames are 0.98 and 0.987. Shelf: 0.98, OutBack over 260 ms, opaque after 45 ms.
- Close (A 496.33 s): one frame at 0.69 opacity and 99.4 % width, then gone. Shelf: 35 ms.
- Zoom to full size: section 15. Full screen in and out: section 16 (C 1237 s is a cut).

## 2. Menus
- Menu bar menus, context menus and the green button's menu are there in one frame and gone in one frame (six times in A).
- Choosing an item (A 683 s): the highlight goes off for about 80 ms, comes back for about 75 ms, then the menu fades: quadratic
  ease-out, 170 ms (rms 1.0 %).

## 3. Control Center and Notification Center
- Control Center opens in place (C 80.95 and 250.70 s, D 378.05 s): fade with a spring 0.22-0.24 / 0.9-1.0 at 60 fps (D: 0.30 / 0.9). The tiles
  start about 1 % too large and settle together. Closing (C 92.2 s): fades in place, 0.26 / 0.9.
- Notification Center (D 55.7 s): slides in from the right, spring 0.28 / 1.0 (rms 0.6 %). Closing: only cuts, not measured.
- A banner coming in (C 1013.97 s, its left edge in 24 frames): slides in from the right, response 0.28-0.34 fits within 4 of 396 pt; Shelf 0.30 / 1.0. Text
  and icon are blurred and faint at first and sharp after about 150 ms (read off the frames, not fitted). One recording. Going away: none found.
- Expanding a tile: section 13. Closing Notification Center: section 14.

## 4. Volume HUD (B 121.45, 130.4, 129.3, 132.1 s)
The menu bar pill lights up at once. The HUD fades in place: in with an ease-in-out of 345-365 ms (rms 0.7-1.0 %), out with a spring 0.26 / 1.0.

## 5. Mission Control (C 1095.93 s)
Closing: x and y of one window with one common start: spring 0.27 / 1.0, rms 2.8 % (Shelf's former 0.35: 5.4 %). One recording, a beta.
Second recording (A_nN4v98-r0, October 2026, 1080p60): one window's outline in three openings and four closings, each group with one common response.
Opening: 0.39 / 1.0, rms 1.7 % (the former 0.35: 2.5 %). Closing: 0.25 / 1.0, rms 2.0 %. Shelf: 0.39 and 0.25.

## 6. Sheets and alerts
- Sheet (B 398.67 s): no zoom. Comes down about 30 pt over 295 ms (ease-in-out, rms 2.0 %) and is opaque after 135 ms (linear). The window behind darkens
  linearly over 255 ms to 0.23 black. The distance is approximate: the recording's scale was inferred.
- Closing (B 401.75 s): fades in place, linear, about 265 ms; the dimming goes with it.
- Alert inside a window (A 876.4 s): zooms from about 0.7 (0.6-0.7 fit equally well), spring 0.17 / 1.0, fade 165-180 ms linear.

## 7. Dock
- Launch bounce (A 218.9 and 124.6 s): one hop 0.69 s, height 0.26 x the tile.
- A pressed icon drops to 0.45 of its brightness in one frame and stays opaque.
- Hiding (A_nN4v98-r0 27.4 and 28.3 s): ease-in-out, 230-250 ms away, 250-270 ms back. One pass each.
- Magnification: section 11. Hiding the menu bar: 12. Cmd+Tab: 10. Stacks: no usable recording (shot list, 19).

## 8. Shading
Fitted on the 512 Pixels stills: what lies behind a surface is known from another still, so blur (Gaussian sigma, pt), saturation and tint can be
solved for. The same fit gives back Shelf's own tint tokens from Shelf's shots. **The wallpaper changes with the time of day** (up to 27 levels between these
stills): a backdrop has to come from a still of the same evening. clean-desktop.png goes with Finder-Eject-Warning, not with Control Center.

| surface | blur | saturation | tint | mean error of the fit, levels |
|---|---|---|---|---|
| menu, light | 15 | 1.98 | white 0.55 | 3.6 |
| menu, dark | 10 | 2.27 | grey 92, 0.50 | 1.8 |
| banner, light | 12-15 | 1.9 | white 0.50-0.52 | 1.3 |
| Control Center, light | 4-5 | 1.80 | grey 81, 0.39 | 0.5 (sliders) |
| Dock, light | 1-3 | 1.72 | grey 148, 0.27 | 0.8 |

- Control Center tile: white hairline top and bottom over a glow gone after 8 pt, dark hairline at the sides. Dock and banner: hairline, glow of about 12 levels, gone after 8 pt.
- Window shadow: the values of SPEC-window-chrome.md 6 are right. Shelf's own frameless apps drew half of it, because the shadow was blurred from a box only 35 px wide.
- Settings, light: title bar 255 and content 247 agree. Apple's sidebar lets a little of the desktop through (up to 16 levels in one corner, at most 6 elsewhere); Shelf's is opaque.

Difference to the stills (tools/dev/desktop-shading.py, mean of |difference|, levels of 255):

| | before | after |
|---|---|---|
| menu, light | 21.2 | 2.5 |
| menu, dark | 13.3 | 2.4 |
| Control Center, light | 8.5 | 1.5 |
| Dock, light | 33.3 | 1.1-3.5 |
| banner, light | not comparable, it stood 10 pt higher | 1.6 |
| window shadow, 2 pt below (light left, %) | 87.2 | 69.8 (macOS 69.6) |

The dark Dock was first judged on Dark-Automatic, where it lies in the shadow of two windows; that still made Shelf look up to 31 levels too bright. On
Style-Clear-Dark nothing lies behind it. Fitted there against the desktop just above and below it (13 places above the icons): tint grey 10, 0.174, rms 0.8.
Mean |difference| 4.3 before, 0.9 after, worst 8.5 and 1.8. No dark still of Control Center or a banner exists (Control Center from a recording: section 17).
Do not fit the dark Dock through the light one of Style-Dark: the desktops of the two stills differ by a tenth in brightness.

**Menus again, with more backdrops.** The ten accent stills (Apperance-Dark-*, Apperance-Light-*) have the same menu over a Notes row in ten colours, and Finder-Menu, Go-Menu
and About-This-Mac-Menu lie over the widgets of Finder-Control-Center, so the desktop behind is known for 23 menus. One tint can't fit them: Apple squeezes the brightness.
With c the blurred desktop (Gaussian 12-15 pt), saturated by s, and L its brightness (0.2126, 0.7152, 0.0722): seen = lift + reach (1 - exp(-L / bend)) c / L, levels of 255.

| | s | lift | reach | bend | mean error of the fit |
|---|---|---|---|---|---|
| light | 1.63 | 133 (white 0.523) | 262 (Shelf 252) | 409 | 3.5 on every menu |
| dark | 1.47-1.59 | 35 (grey 117, 0.30) | 136-198 | 153-247 | 1.8 where the desktop is known exactly |

Over the coloured rows Apple's dark menu gets as bright as 127, where its own labels (white at 0.85) have 3.2:1. Shelf stops at 99, 4.5:1. Labels are 0.85 and disabled ones and
shortcuts 0.25 of black or white in both modes, as Shelf's.

**Centre panels.** Not one tint either: grey 54 over the blur, 0.68 at the top of the panel, straight down to 0.23 at its bottom, in both the results panel (410 pt) and Apps (520 pt);
blur 10-13 pt, saturation 1.46, median error 1.5.

## 9. Popovers (A 750.4, 782.6 and 752.4 s, Safari's page menu; C 836.3 and 833.5 s, Maps)
They grow out of the tip of their tail. Safari, two openings: scale from 0.25 with a spring 0.30 / 0.8 (rms 0.7 and 1.1 %), fade 180 ms ease-in-out. Going: back
towards the tip while fading, gone in about 85 ms; the last measurable scale was about 0.75. Maps opens the same way (outline only, not fitted); its closing
shrinks further before it is gone.

# From here on: December 2026, second round (branch gg-motion3)

Recordings (YouTube; the files stay in `~/.cache/shelf-dev/motion3/video` on the owner's PC and are not in git). "26" = macOS 26 Tahoe, used where no
recording of 27 shows the surface; whether 27 kept that value is an assumption.

| id | macOS | date | fps | what it was used for |
|---|---|---|---|---|
| 4qpntiGjU0Q | 27 | July 2026 | 60 | Control Center tile opening up |
| cNt174HAnnE | 27 | July 2026 | 60 file, about 25 real pictures/s | Cmd+Tab, zoom |
| 0SIuY7-09bw | not stated | December 2026 | 60, a filmed screen | Cmd+Tab |
| uWjAhN8rUb8 | 27.0 beta 2 | June 2026 | 60, screen recording | size of magnified Dock icons, dark Control Center |
| Dp1tRkrGHEA | 27 | 2026 | 60 | Notification Center opening |
| 2TDPV6gu6jc | 26 | May 2026 | 60 file, about 30 real pictures/s | Notification Center closing, full screen |
| G3MZaTjIVYc | 26 | December 2025 | 60, screen recording | Dock magnification |
| 6mB9rNF6n4c | 26 | December 2025 | 60, screen recording | menu bar over full screen |

Method: repeated pictures are dropped, then one curve with one duration is fitted to all passes together, each pass with its own start. "rms" is in % of
the range. One picture is 17 ms at 60 fps, 33-40 ms in the slower ones: **a single duration is not known better than about +-10 ms (60 fps) or +-20 ms
(25-30 fps)**, so the +-8 ms of IDEA2.0 12.2 can be held against the fitted value but not against the real Mac. Shelf's side: tools/dev/motion-check.py.

## 10. Cmd+Tab (0SIuY7-09bw, five closings; cNt174HAnnE, five closings)
The panel is there within one or two pictures. After Cmd is released it fades in place, without a zoom, while the app is already in front: ease-in-out
240 ms, rms 2.8 % (250 and 220 ms in the two recordings alone). A straight line over 165 ms fits as well (2.9 %); the ease was taken because it is what the
Dock and HUD use.

## 11. Dock magnification (G3MZaTjIVYc 60.7 and 63.9 s; uWjAhN8rUb8 634.13 s)
- Size at d tiles from the pointer: rest + (peak - rest) x cos(pi d / 6), nothing from three tiles on. 26: 14 icon heights read by hand, rms 1.6 % (free
  width 2.99 tiles). **Checked on 27** with a single picture: pointer 0.1 tile off an icon, heights 70, 94, 104, 96, 75 px for the five nearest, the curve says
  70, 94, 104, 97, 75; the next icon is 44 px where it says 41. Shelf had a raised cosine, (1 + cos(pi d / 3)) / 2: rms 11 %, neighbours too small.
- Pointer in: ease-in-out 165 ms, rms 1.2 %. Pointer out: ease-in-out 150 ms, rms 1.4 %. One pass each, 26.

## 12. Menu bar over a full-screen app (6mB9rNF6n4c 29.82, 41.08, 45.95 s in; 41.72 s out)
Slides at constant speed: in 145 ms (rms 2.8 %), out 150 ms (rms 0.8 %). It also seems to fade a little on the way in; not fitted, not copied.

## 13. Control Center tile opening up (4qpntiGjU0Q 107.8 s, back 110.6 s)
The tile itself becomes the module's panel: it glides to the top of the grid while it takes its full size, over the other tiles, which fade where they are.
Position spring 0.24 / 1.0 (rms 1.1 %), width 0.21 / 1.0 (1.3 %), other tiles 0.19 / 1.0 (2.1 %). Going back is one picture: panel gone, grid there.
Shelf uses one spring of 0.225 for position and size. One recording of one module (Keyboard Brightness).

## 14. Notification Center by click
Opening on 27 (Dp1tRkrGHEA 677.93 s): spring 0.32 / 1.0 over 320 px, rms 0.6 %. On 26 (2TDPV6gu6jc 166.1 s) 0.31. Closing on 26 (172.62 s): spring 0.32 /
1.0 over 380 px, rms 0.4 %, or cubic ease-out 280 ms over 360 px, 0.3 %. Response and distance trade off in the fit; over the 371 pt Shelf's column travels,
0.30 stays within 1.7 % of the first and 0.5-1.6 % of the second. The passes at 178-188 s fit no common curve; they are probably trackpad swipes.
Shelf closed with a 240 ms ease-in before; now 0.30 both ways.

## 15. Zoom / Fill (cNt174HAnnE 867.95 and 239.70 s)
Position and size together: cubic ease-out 280 ms, rms 2.3 % (CSS `ease` 265 ms: 1.5 %; it was not taken, because KWin's scripted effects only have Qt's
named curves). About seven real pictures per pass. The old picture is gone after about 100 ms (read off the frames).

## 16. Full screen (2TDPV6gu6jc, in 301.15 s, out 315.80 s; 26)
The window grows in place while the desktop slides sideways behind it, and shrinks in place while the desktop comes back. Exponential ease-out: in 680 ms
(rms 0.9 %), out 640 ms (rms 0.7 %); 98 % of the way is done after 56 % of the time. Old and new picture cross-fade in the first 100 ms.
Shelf let the window slide in from the right with its new Space. Now it is on every Space until the motion is over, so it stays where it is.

## 17. Dark Control Center glass (uWjAhN8rUb8 464.5 and 629.2 s)
The first dark reference. The desktop behind is known from the pictures before it opens. Fit on five places without text: blur 3 pt, saturation 1.41, tint grey
86 at 0.37, mean error 3.1 levels. Shelf's light glass (grey 81 at 0.39, saturation 1.8) is within **3.3-3.5 levels on average, 99th percentile 32**; the old
dark veil (white at 10 %) was 16 off, 99th percentile 41-46. 12.2 asks for 4 and 16: the mean is met, the percentile is not. The large differences lie at an
orange disk icon, where video compression, clipping and the refraction of the edge add up; they were not separated. The figures compare the glass formula with the
recording, not a screenshot of Shelf with the same wallpaper.
Seen, not measured: near its rounded corners the glass folds what lies behind it much more strongly than Shelf's lens does.
Other recordings are filmed screens or graded; their colours say nothing at a level of 4 of 255. No shading of Cmd+Tab, banners or the module panel was derived.

## 18. Shelf against these values
Shelf measured in the nested session at 239.76 Hz (dark; light agrees), rms at the target's duration and the duration that fits best. "Before" is read from the
code of f281888. Limits (IDEA2.0 12.2): rms 2 %, 8 ms.

| surface | target | before | after: rms, best fit | met |
|---|---|---|---|---|
| Cmd+Tab in | one picture | fade 100 ms | one frame | yes |
| Cmd+Tab out | ease-in-out 240 ms | gone at once | 1.4 %, 236 ms | yes |
| Magnification, shape | quarter cosine, 3 tiles | raised cosine, 11 % off | same formula as the target | yes |
| Magnification in | ease-in-out 165 ms | ease-out 110 ms | 0.5 %, 167 ms | yes |
| Magnification out | ease-in-out 150 ms | ease-out 240 ms | 0.7 %, 152 ms | yes |
| Menu bar in | linear 145-150 ms | spring, 370 ms | 1.0-1.1 %, 150 ms | yes |
| Menu bar out | linear 150 ms | ease-in 240 ms | 1.0-1.8 %, 150-154 ms | yes |
| Control Center tile, others fading | spring 0.19 | at once | 0.9-1.1 %, 0.192 | yes |
| Control Center tile, panel | spring 0.24 / 0.21 | at once | 0.225 set; only looked at, frame by frame | not measured |
| Control Center tile, back | one picture | one frame | one frame | yes |
| Notification Center in | spring 0.30 (14) | 0.28 | 1.0-1.2 %, 0.300-0.302 | yes |
| Notification Center out | spring 0.30 (14) | ease-in 240 ms | 1.1-1.3 %, 0.296-0.298 | yes |
| Zoom in, out | cubic ease-out 280 ms | KWin's maximize effect | 0.4-0.5 %, 278 ms | yes |
| Full screen in | exponential 680 ms, in place | slid in from the right | 0.3 %, 676-680 ms | yes |
| Full screen out | exponential 640 ms | KWin's effect | 0.3-0.4 %, 634-636 ms | yes |

The rows for magnification, the menu bar, Control Center's tile and Notification Center were measured again on 29 December, played 8 times slower
(motion-check.py, MOTION_SLOW=8; light and dark) without the graphics card. They had read 2.0-2.8 % and up to 22 ms over, for two reasons:
- The instrument: the place of Notification Center was looked for in too few of its pixels and jumped to a wrong one, and a capture falls at any moment of a frame.
- Shelf: **the start of every motion was lost.** The clock ran while the surface was still being mapped or the panel built, and the first step waited for a 16 ms
  timer. First seen: menu bar in at 25-29 % of its way, out at 11 %, Control Center's tile at 8-9 %. Now 4 %, 4 % (one pixel of 28) and 1 %: motions begin with the
  first picture of their surface (FirstFrame.qml), and the animation clock makes its first steps 4 ms apart (motion.cpp).
At full speed in software the menu bar passes too (0.9-1.8 %, 150-152 ms). The large surfaces only get some 40 pictures a second there: Notification Center 2.3-2.4 %
and 0.300-0.320, the tile 2.2-2.7 % and 0.188-0.202. That says nothing about 240 Hz on the graphics card, where these rows have not been measured again.

Turned round half way, zoom, full screen, Control Center and its tile, Notification Center, stacks and menus go on from where they are, without a jump. No
recording shows an interrupted motion, so whether macOS does the same is still unknown. Reduce Motion: the menu bar, magnification, Notification Center and the
Control Center tile change in one frame; zoom and full screen follow KWin's own switch; Cmd+Tab keeps its fade.

KWin's timeline counts whole milliseconds and drops the rest of every frame, so scripted effects ran 4 % long at 240 Hz and 11 % at 180 Hz. shelf-glass now
tells windowmotion the factor per window; the same figures come out at 239.76, 200 and 180 Hz.

## 19. Shot list for the owner
No public recording shows these well enough; Shelf's behaviour is unchanged there. For all of them:
- QuickTime Player or Cmd+Shift+5, **full screen, not a camera**, on the display with the highest rate (120 Hz ProMotion if there is one, else 60). Note the macOS
  version, the display's rate and size, and whether the file really has 120 or 60 pictures per second.
- Plain setup: a wallpaper with clear shapes (not a flat colour), always the same one; no other windows unless stated. Reduce Motion and Reduce Transparency
  off, Liquid Glass slider in the middle, Dock at the bottom. Hold still for one second before and after every action:
  the still picture is the backdrop the glass is fitted against.
- **Every item three times in light and three times in dark**, normal speed. Do not use Shift (slow motion).
- "Reversed" means: do the opposite about a tenth of a second after the start, three times. It is the only way to learn how macOS handles interruptions.

| # | surface | what to do | extra settings |
|---|---|---|---|
| 1 | Banner leaving by itself | send a notification (`osascript -e 'display notification "Text" with title "Title"'`), do not touch the mouse, record until it is gone | style Temporary |
| 2 | Banner swiped away | the same; two-finger swipe right on it, once slowly, once with a flick; once let go half way | trackpad |
| 3 | Banner closed by its x | hover, click the x | - |
| 4 | Second banner while one stands | send two, one second apart | - |
| 5 | Notification Center by click | click the clock; wait 1 s; click the clock again. Reversed: click twice quickly | four widgets, two notifications |
| 6 | Notification Center by swipe | two fingers from the right edge, slowly to half, back, then all the way; then a flick | trackpad |
| 7 | Clear a notification, Clear All | click x on one; then on a stack | five notifications of two apps |
| 8 | Stack in the Dock, fan | click Downloads, wait 1 s, click again. Reversed | View as Fan, 6 files |
| 9 | Stack, grid | same, then open a folder in it | View as Grid, 20 files |
| 10 | Stack, list | same | View as List |
| 11 | Magnification | pointer from above straight down onto an icon, 1 s, straight up. Then slowly and quickly along the whole Dock | Size a third, Magnification at the maximum |
| 12 | Cmd+Tab | hold Cmd, Tab, wait 1 s, Tab twice, release. Then a quick tap. Then hold and Esc | five apps open |
| 13 | Control Center tile | open Wi-Fi, back; Focus, back; Sound, back; Now Playing, back. Reversed | default layout |
| 14 | Menu bar over a full-screen app | Safari full screen, pointer to the top edge, 1 s, away. Reversed | menu bar hidden in full screen |
| 15 | Menu bar hidden on the desktop | the same on the desktop | Automatically hide: Always |
| 16 | Zoom | double-click a title bar, 1 s, again. Reversed | TextEdit window, a third of the screen |
| 17 | Fill and halves | green button > Fill; Left; Right; Return to Previous Size | the same |
| 18 | Tiling by dragging | drag a window to the left edge, hold 1 s, move away, back, let go; the same at the top | a striped or busy window behind |
| 19 | Full screen | green button, 1 s after it is done press it again. Reversed with Ctrl+Cmd+F | the same window |
| 20 | Dark stills | Cmd+Shift+3 of: Control Center, a banner, Cmd+Tab, the Wi-Fi module; then the same desktop without them, within a minute | Dark, at 2x |

What each one settles: 1-4 banners, 7-10 stacks and clearing (never measured); 5, 6, 11-19 the values of 10-16 on 27 itself, and all interruptions; 20 the dark shading.
