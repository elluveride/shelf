# macOS 27 centre panels (Search or Ask, Siri, Apps): motion and shading, measured

Sources, measured frame by frame (Dec 2026). Frames and strips: `~/.cache/shelf-dev/center/{fr,sheets}` on the owner's PC.
- A: YouTube Bg3CEMBdow0 (ZolloTech, macOS 27.0 release, 1080p60 screen recording): Search or Ask open 408.08 s, results 415.8 s, close 446.0 s.
- B: YouTube KXPbf8T5GM0 (1080p60 file, screen content updates at about 30 fps): Siri thinking 100.9 s, answer 105.7 s.
- C: YouTube aY7ad806IDc (27.0 beta 3, camera filming a MacBook, 60 fps): Apps opens 220.98 and 227.5 s, closes 219.78 s.
Timing precision: one frame (17 ms) for A and C, two frames for B. Static geometry and colours: SPEC-spotlight-apps.md.

## 1. Open: Search or Ask pill, and Apps (pill + panel together)
It appears slightly TOO LARGE and settles down to size. It does not grow from smaller.
| frame (60 fps) | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| scale (width / final) | 1.083 | 1.062 | 1.044 | 1.031 | 1.016 | 1.008 | 1.003 | 1.000 |
| strength (diff / final) | 0.49 | 0.76 | 0.99 | 0.99 | 0.99 | 1.0 | 1.0 | 1.0 |
Fit: scale 1.10 -> 1.00, quadratic ease-out, about 135 ms; opacity 0 -> 1 in about 50 ms. No overshoot, content sharp. Scaled about the
centre. Apps (C) shows the same: pill, panel and icons as one group, first visible frame about 7 % too large, settled in about 6 frames.
In A the pill is a flat translucent grey for 24 frames before it turns black; taken as an artefact (window not yet key), don't copy.

## 2. Results panel appearing under the pill (typed query)
Top edge pinned to the pill's bottom; it grows out of the top centre while the content sharpens from a blur.
| frame | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 13 | 19 | 22 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| width / final | .42 | .52 | .64 | .69 | .76 | .84 | .90 | .94 | .965 | .99 | 1.0 | 1.008 | 1.005 | 1.0 |
| height / final | .37 | .50 | .59 | .67 | .74 | .83 | .88 | .92 | .96 | .985 | 1.0 | 1.012 | 1.003 | 1.0 |
| strength | .05 | .13 | .21 | .32 | .45 | .58 | .70 | .79 | .87 | .93 | .96 | .99 | 1.0 | 1.0 |
Full size after about 185 ms, about 1 % overshoot, at rest after about 370 ms: a slightly underdamped spring (damping about 0.83).
The first frames' widths are lower bounds (the panel is nearly invisible). Rows are blurred until about frame 9, sharp by frame 11-12.

## 3. Close (all of them)
Content and glass blur and fade in place, no visible zoom. Strength per frame: .67, .32, .17, .06, 0: about 80 ms.

## 4. Siri (Jarvis) flow
1. Return: the query text fades (about 50 ms) while a white dot appears at the leading side; the pill then shrinks, top edge fixed and centred,
   to a small capsule in about 200 ms; the "Show Results" chip below blurs away. The dot opens into a ring of about 7 white dots of varying
   size with a soft glow, turning.
2. Thinking: a small near-black capsule: dot ring + grey status text ("Working", then "Searching for ..."). The text slides in under a soft
   edge and the capsule's width springs to fit it (about 250 ms), up to a maximum; longer text scrolls and fades at both ends.
3. Answer: the capsule grows downward and outward into the card in about 270 ms (top edge fixed), content blurred at first, then sharp;
   Growth as a share of the way from capsule to card, B and the MacMost recording (30 fps) agree: 0.61-0.67 after 100 ms, 0.85-0.88 after
   167 ms, 0.96-0.98 after 217 ms. Springs from one common start: width response 0.40, damping 0.82; height 0.44, 0.85. Compare growth, not size: B's capsule starts much wider.
   the text appears line by line, each new line fading in from a blur.
4. Card: close (x) button top left, expand button top right (opens the app), the question faint at the top, "Ask Siri" field with + and mic
   at the bottom. No coloured rim anywhere: Shelf's rainbow edge (SiriRim.qml) has no counterpart in macOS 27.

## 5. Shading
- Pill, thinking capsule and answer card: vertical gradient, near-black at the top, clearing to blurred glass at the bottom. On the tall card the
  top third is near-black and the bottom third is almost only blur.
- All of them cast a soft shadow, stronger below (see B; also 27-Golden-Gate-Apps.png and -Spotlight-Search-v2.png).
- Results and Apps panels: medium tint, wallpaper clearly visible and strongly blurred; hairline rim, lighter at the bottom corners.
- Measured on the stills against the clean desktop (clean-desktop.png): blur sigma about 8-14 pt (shapes of the wallpaper stay visible), chroma
  about 0.8 of the desktop's, no refraction. Shadow: -31 % right below a panel, -18 % at its sides, -6 % above.
- Compare with tools/dev/center-shading.py. Its backdrop must be aligned to the pixel: 28 px off already looked like a wrong tint.
