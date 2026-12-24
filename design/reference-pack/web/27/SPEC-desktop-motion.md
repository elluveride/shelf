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
- Zoom to full size, full screen in and out: no usable recording (C 1237 s is a cut).

## 2. Menus
- Menu bar menus, context menus and the green button's menu are there in one frame and gone in one frame (six times in A).
- Choosing an item (A 683 s): the highlight goes off for about 80 ms, comes back for about 75 ms, then the menu fades: quadratic
  ease-out, 170 ms (rms 1.0 %).

## 3. Control Center and Notification Center
- Control Center opens in place (C 80.95 and 250.70 s, D 378.05 s): fade with a spring 0.22-0.24 / 0.9-1.0 at 60 fps (D: 0.30 / 0.9). The tiles
  start about 1 % too large and settle together. Closing (C 92.2 s): fades in place, 0.26 / 0.9.
- Notification Center (D 55.7 s): slides in from the right, spring 0.28 / 1.0 (rms 0.6 %). Closing: only cuts, not measured.
- Expanding a tile, banners coming and going: no usable recording.

## 4. Volume HUD (B 121.45, 130.4, 129.3, 132.1 s)
The menu bar pill lights up at once. The HUD fades in place: in with an ease-in-out of 345-365 ms (rms 0.7-1.0 %), out with a spring 0.26 / 1.0.

## 5. Mission Control (C 1095.93 s)
Closing: x and y of one window with one common start: spring 0.27 / 1.0, rms 2.8 % (Shelf's former 0.35: 5.4 %). One recording, a beta.
Opening is cut away: not measured, Shelf keeps 0.35.

## 6. Sheets and alerts
- Sheet (B 398.67 s): no zoom. Comes down about 30 pt over 295 ms (ease-in-out, rms 2.0 %) and is opaque after 135 ms (linear). The window behind darkens
  linearly over 255 ms to 0.23 black. The distance is approximate: the recording's scale was inferred.
- Closing (B 401.75 s): fades in place, linear, about 265 ms; the dimming goes with it.
- Alert inside a window (A 876.4 s): zooms from about 0.7 (0.6-0.7 fit equally well), spring 0.17 / 1.0, fade 165-180 ms linear.

## 7. Dock
- Launch bounce (A 218.9 and 124.6 s): one hop 0.69 s, height 0.26 x the tile.
- A pressed icon drops to 0.45 of its brightness in one frame and stays opaque.
- Magnification, stacks, hiding the Dock and the menu bar, Cmd+Tab: no usable recording.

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

The dark Dock (8.2 before, 8.4 after) can't be judged: in the only still it lies in the shadow of two windows. No dark still of Control Center or a banner exists.
