# macOS 27 Golden Gate wallpapers

Downloaded 2026-12-01. These are Apple assets for private local use only. Do not commit them (`apple-assets/` is gitignored).
I checked each file by eye. The same artwork appears on 512pixels.net, 9to5mac.com and betaprofiles.com.

| File | Variant | Resolution | Size (bytes) | Source |
|---|---|---|---|---|
| golden-gate-dynamic.heic | Default "Golden Gate" wallpaper (stylized 27 ribbons), dynamic Light/Dark appearance HEIC. Original Apple file extracted from the beta | 6016x3900 per frame, 2 frames | 20,423,233 | https://wallpapers.betaprofiles.com/wallpapers/2026/06/macos-27-golden-gate-wallpaper-dynamic-8accaf32.heic (page: https://betaprofiles.com/wallpaper/macos-27-golden-gate-wallpaper/) |
| golden-gate-light-6k.png | Default, Light. Frame 0 of the HEIC, decoded to PNG with ImageMagick (made locally) | 6016x3900 | 18,718,943 | Made from golden-gate-dynamic.heic |
| golden-gate-dark-6k.png | Default, Dark. Frame 1 of the HEIC, decoded to PNG with ImageMagick (made locally) | 6016x3900 | 16,882,817 | Made from golden-gate-dynamic.heic |
| golden-gate-light.png | Default, Light. Static PNG extracted from the beta | 4480x3088 | 7,065,687 | https://wallpapers.betaprofiles.com/wallpapers/2026/06/macos-gold-gate-wallpaper-light-74b0d627.png |
| golden-gate-dark.png | Default, Dark. Static PNG extracted from the beta | 4480x3088 | 5,506,508 | https://wallpapers.betaprofiles.com/wallpapers/2026/06/macos-gold-gate-wallpaper-dark-49affd5f.png |
| golden-gate-bridge-sunset.jpg | Alternate wallpaper added in Developer Beta 3: Golden Gate Bridge photo at sunset from the beach. 512 Pixels calls it "Golden Gate Bridge" | 7396x3900 | 3,153,702 | https://wallpapers.betaprofiles.com/wallpapers/2026/07/macos-golden-gate-sunset-wallpaper-2364b7fa.jpg (page: https://betaprofiles.com/wallpaper/macos-golden-gate-sunset-and-night/) |
| golden-gate-bridge-night.jpg | Alternate wallpaper added in Developer Beta 3: aerial photo of the Golden Gate Bridge at night, with the moon | 7396x3900 | 2,587,659 | https://wallpapers.betaprofiles.com/wallpapers/2026/07/macos-golden-gate-night-wallpaper-1b3b870d.jpg |

## HEIC details
- The XMP field `apple_desktop:apr` decodes to the bplist `{l: 0, d: 1}`. This is an appearance-based dynamic wallpaper: frame 0 is Light and frame 1 is Dark. It is not a solar or time-of-day wallpaper (it has no `solar` or `h24` metadata).
- Each frame is stored as 1024x576 HEVC tiles.
- The HEIC uses a wider 6016x3900 crop. The static PNGs use a 4480x3088 crop (1.45:1), which shows a little more at the top and bottom.

## Files not saved
- 512 Pixels 6K files (https://media.512pixels.net/downloads/macos-wallpapers-6k/27-Golden-Gate.png and 27-Golden-Gate-Dark.png, 6016x4147, about 23 MB and 21 MB). These are the same 4480x3088 art upscaled by 1.343x, so they are not originals.
- 512 Pixels https://media.512pixels.net/downloads/macos-wallpapers-6k/27-Golden-Gate-Bridge.jpg (4096x2160, 3.4 MB). This is the same image as golden-gate-bridge-sunset.jpg at a lower resolution.
- Golden Gate aerial dynamic screensaver/wallpapers (five videos by beta 6). These are videos. 9to5mac only posted 4096-wide still frames (https://9to5mac.com/2026/08/17/macos-27-golden-gate-beta-6-adds-fifth-dynamic-wallpaper-get-them-all-here-gallery/). I found no source for the original video files.
- No Apple original HEIC exists for the Sunset and Night bridge photos. The JPGs above are the best copies available.
