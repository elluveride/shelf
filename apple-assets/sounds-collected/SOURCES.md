# macOS system sounds — sources

Personal use only. All files are Apple's originals (no re-encoding) except `login.mp3` (a third-party MP3 rip).
Verified with ffprobe on 2026-12-02.

| Shelf file | Apple original | macOS path | Format / duration | Source |
|---|---|---|---|---|
| `alert.aiff` | Tink.aiff — shown as **"Boop"** in System Settings; the factory-default alert sound since Big Sur | /System/Library/Sounds/Tink.aiff | AIFF PCM 24-bit 48 kHz stereo, 0.564 s | BigSurSounds (below) |
| `notification.aiff` | Same file as alert. macOS notifications that use the default sound play the user's chosen alert sound (Boop by default); there's no separate "notification" file. | — | 0.564 s | same |
| `screenshot.aif` | Screen Capture.aif | /System/Library/Components/CoreAudio.component/Contents/SharedSupport/SystemSounds/system/Screen Capture.aif | AIFF 24-bit 48 kHz stereo, 0.327 s | BigSurSounds `sounds/system/Screen_Capture.aif` |
| `trash.aif` | empty_trash.aif (crumpling paper) | …/SystemSounds/finder/empty_trash.aif | AIFF 24-bit 48 kHz stereo, 0.825 s | BigSurSounds `sounds/finder/empty_trash.aif` |
| `volume-tick.aiff` | volume.aiff (volume-key feedback "pop") | /System/Library/LoginPlugins/BezelServices.loginPlugin/Contents/Resources/volume.aiff | AIFF 16-bit 44.1 kHz mono, 0.382 s | freysie/volume-remote `iOS/volume.aiff` (committed 2023-02-01, macOS Ventura era) |
| `login.mp3` | Mac startup chime (Big Sur and later). It lives in firmware, not on disk, so every copy is a recording. | n/a | MP3 48 kHz stereo, 3.878 s | gxanshu/macos-bigsur-sound-theme-linux `sounds/mac-os-big-sur-startup.mp3` |

## alerts/ — the full set of 14 alert sounds from /System/Library/Sounds
These are the redesigned Big Sur+ versions, not the classic 2001-era ones: 24-bit, 48 kHz, stereo. The file names are unchanged,
but System Settings shows newer display names (mapping from the Sound pane's AlertSounds.loctable):

| File | Settings name | Duration (s) |
|---|---|---|
| Basso.aiff | Mezzo | 0.768 |
| Blow.aiff | Breeze | 1.402 |
| Bottle.aiff | Pebble | 0.773 |
| Frog.aiff | Jump | 0.719 |
| Funk.aiff | Funky | 2.163 |
| Glass.aiff | Crystal | 1.650 |
| Hero.aiff | Heroine | 1.057 |
| Morse.aiff | Pong | 0.704 |
| Ping.aiff | Sonar | 1.502 |
| Pop.aiff | Bubble | 1.627 |
| Purr.aiff | Pluck | 0.758 |
| Sosumi.aiff | Sonumi | 1.539 |
| Submarine.aiff | Submerge | 1.492 |
| Tink.aiff | Boop (default) | 0.564 |

Source: https://github.com/ThisIsNoahEvans/BigSurSounds (`BigSur-Sounds-All.zip`, extracted from macOS 11 Big Sur beta 1).
Cross-check: https://github.com/extratone/macOSsystemsounds `aiff/aiff.zip` (Feb 2022, Monterey era) has a byte-identical Tink.aiff
(md5 346834e9…), so the files didn't change from macOS 11 to 12.

## Notes and caveats
- No macOS 26 (Tahoe) or 27 rip was available. Sources from Sequoia 15.6 and Tahoe 26.x still list the same 14 files in
  /System/Library/Sounds under the same names, but I couldn't byte-verify those versions.
- Default alert sound: "Boop" = Tink.aiff (Reddit r/MacOS on Big Sur; apple.stackexchange on Sonoma; emmercm/dotfiles).
- File name → display name mapping: https://everywherefast.com/blog/system-sounds-location-mac and
  https://talk.tidbits.com/t/apples-magic-sound-file-renaming/26805
- volume.aiff location: https://apple.stackexchange.com/questions/151068
- Messages' incoming-message sound (ReceivedMessage.caf) was available but not added: Shelf has no slot for it.
  Get it from BigSurSounds `sounds/alerts/ReceivedMessage.caf` if needed.
- Importer note: the files in `alerts/` will classify as sounds named basso, blow, … They don't collide with Shelf ids.
