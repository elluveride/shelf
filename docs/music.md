# Music

Music is one app, `org.shelf.music`, with the service of your choice behind it ("Choosing the service", below). Unless something
else is said, this page is about YouTube Music.

YouTube Music in a window of its own, drawn by Zen Browser with every browser part hidden, with the Better Lyrics extension.
The Dock and Spotlight start `shelf-music`:

| Command | Does |
|---|---|
| `shelf-music` | opens Music, or brings its window forward |
| `shelf-music --lyrics` | Better Lyrics' settings and theme editor in a small window |
| `shelf-music --home`, `--back` | back to YouTube Music, one page back |
| `shelf-music --quit` | quits |

## Choosing the service

`[Music] service` in `~/.config/shelf/shell.conf`: `youtube`, `spotify`, `apple` or `none`. No key means `youtube`: who had Shelf
before is never asked. On a new account `shelf-firstrun` writes `ask`, and the Setup Assistant has a page for it; later it is System
Settings > Desktop & Dock > Music. `shell/backend/musicservice.h` holds the services' own names (window ids, players, profiles).
The Dock, Spotlight, the Apps view, media keys, Now Playing, banners and menus only know Music.

| | What opens | Needs |
|---|---|---|
| YouTube Music | the web player, with Better Lyrics | Zen Browser |
| Spotify | Spotify's own app, unchanged | `com.spotify.Client` from Flathub, or `spotify-launcher` / `spotify` if one is there |
| Apple Music | the web player, in a profile of its own (`shelf-music-apple`) | Zen Browser with Widevine |
| None | nothing; Music leaves the Dock and its pin keeps its place. Nothing is uninstalled | |

If the app is missing, the page says what it is and who makes the package. Only the Install button installs it, through the App Store's
Flatpak code (`apps/common/musicsetup.cpp`), and the service changes when that has worked. Get Started doesn't stop a download.

**Spotify.** Its own desktop entry is hidden while it is Music and comes back with another service. Shelf gives it the title bar,
icon, name and menus; menu items without a safe way into the app are greyed out. Flathub's package was chosen over Arch's
`spotify-launcher` (December 2026):

| | Flathub | `spotify-launcher` |
|---|---|---|
| Install | an administrator at the PC isn't asked for a password (Flatpak's polkit rule); with Flathub set up per user nobody is | needs root |
| Updates | the App Store | the launcher loads Spotify's newest itself |
| Window, player | `spotify`, `org.mpris.MediaPlayer2.spotify` | the same names |
| Who packages it | volunteers; Flathub marks it as not verified by Spotify | an Arch packager; the app comes from Spotify's server |

**Apple Music.** `session/music/apple/` holds what differs from YouTube Music: preferences, a small style sheet (Apple's look stays),
and `page.js`, which steers Apple's documented MusicKit object. The songs are protected and need Google's Widevine, which Shelf
doesn't bring along. Zen loads it from Google when the page first asks. Until then the page can't play anything, not even previews,
and a line at the bottom of the window says so. Zen 1.28b for Linux accepts Widevine. Zen signs only its Windows and macOS builds
for Widevine's stricter check, so whether Apple's server lets the Linux build play full songs is not known. **Nobody has tried it signed in**, so the
Setup Assistant and Settings don't offer it (nobody has heard full songs on Linux with it yet). To try it: `offerApple=true` under `[Music]` in
`~/.config/shelf/shell.conf`, then Settings > Desktop & Dock > Music.

Tests: `tools/dev/music-services.sh` (nested: question, install from a stand-in for Flathub, one Music),
`tools/dev/music-apple.py` (real Zen, public pages, signed out), `test_shelf_music.py` `Service`, `tst_setupflow.cpp`.

## First start

1. Open Music. The first start downloads Better Lyrics from addons.mozilla.org (1.6 MB, checked against Mozilla's checksum).
   Without internet Music opens anyway, after 4 seconds at most (1 second at later starts). What is still loading then goes on
   beside Music, and the lyrics are there at the next start.
2. Click Sign in and sign in to Google once. Music has its own cookies, so being signed in in Zen doesn't count here.

Zen updates Better Lyrics. If you remove it, it stays removed; delete `shelf-music.json` in the profile to get it back.

## Using it

- Red light, Cmd+W: closes the window, the music goes on. Music keeps its dot in the Dock and gets no tile; a click on it (or
  Cmd+Tab, Spotlight) brings the window back. Yellow light, Cmd+M: a tile, as everywhere. Cmd+Q and the Dock's Quit end it.
- Shortcuts, except in a text field: Space, Cmd+Right and Cmd+Left (next, previous), Cmd+Up and Cmd+Down (volume), Cmd+L
  (current song), Cmd+F (search), Cmd+U (Up Next), Shift+Cmd+F (full-screen player), Opt+Cmd+M (MiniPlayer).
- Window > Switch to MiniPlayer: a small player above all windows in place of the big one. Drag it anywhere, it remembers its place.
- Settings > Notifications > Music > "When song changes": a banner for each new song while Music isn't in front. Off at first.
- In the menus, what YouTube Music has nothing for is greyed out.
- Empty parts of the page's top row move the window.
- Cmd+, opens the lyrics settings. Cmd+[ and Cmd+] go back and forward.
- On every page that isn't YouTube Music (sign-in, Better Lyrics' theme gallery) a bar at the top shows the address and
  "Back to Music". Cmd+Shift+H and `shelf-music --home` do the same.
- Links to other sites open in the default browser, four in ten seconds at most. Google's sign-in stays in the window, and for
  15 minutes after its last page so does the sign-in server of a school account it leads to (`shelf.music.sign-in-minutes`).
  A long address is shown by its end, because the end says whose it is. Only YouTube Music itself may hide the bar in full screen.
- Downloads ask where to save.

- Covered whole by another window, minimized or closed, the page rests: no drawing, only the sound (figures below).

## How it works

| Where | What |
|---|---|
| `tools/shelf-music` | profile, Better Lyrics, start, one instance |
| `session/music/user.js` | preferences: a marked block in the profile's `user.js`; lines outside it stay |
| `session/music/userChrome.css` | hides the browser; the traffic lights come from `session/zen/userChrome.css` |
| `session/music/userContent.css` | the look of the page |
| `session/music/lyrics-theme.css` | the lyrics theme Better Lyrics starts with; whoever uses it owns it from then on (`session/music/README.md`) |
| `session/music/companion/` | an extension with access to Zen's own window: links, closing, keys, the bar, commands |

The profile is `~/.var/app/app.zen_browser.zen/shelf-music` (Flatpak) or `~/.local/share/shelf/music` (Zen from a package). The
normal Zen profiles are never read or changed. Deleting the folder resets Music, sign-in included.

**Window id.** KWin 6.8 only lets a Flatpak use window ids that begin with its own, so that no app can pass for another. Music's
windows are therefore `app.zen_browser.zen.org.shelf.music`, and `org.shelf.music` with a Zen from a package. The desktop file
is `org.shelf.music` and names the long id as its `StartupWMClass`.

**Closing.** The window isn't unmapped, because Zen would stop with its last window. The companion asks the shell, the shell asks the
glass effect (`CloseWindows`), and KWin minimizes the window at once and leaves it out of the switcher. That mark is KWin's
`skipSwitcher`, so a shell that starts anew still knows it. If the shell doesn't answer, the window is minimized with a tile: it can
always be reached.

**Resting.** On Wayland nobody tells Zen that another window covers it, and it drew on at full rate. The shell knows
(`WindowTracker::isCovered`: one window used later lies over all of it, on the same Spaces) and says `covered` after a second and
`seen` at once; the companion then switches the page's drawing off as Zen does for a minimized window. Several windows that cover
it only together don't count. What moves for ever on the page is paused first: Zen keeps the last picture, and would go on moving it.

**What it costs.** Dec 27 2026, `tools/dev/music-cost.py`, a song with a film, nested session 1440 x 900, dark; percent of one core
for all of Zen, each state measured twice while other work ran on the PC. "Before": the page didn't rest when covered, a small
hidden box of Zen's scrolled itself into sight at every frame, and `page.js` answered its own changes. The PC's load was 21 to 31
in that run, 6 to 11 in the second and 15 to 24 in the third, so not all of the difference is ours.

| | before, 60 Hz | 60 Hz | 240 Hz |
|---|---|---|---|
| Full player, lyrics, colours drifting | 135 to 144 | 78 to 84 | 128 to 159 |
| the same, colours still | 126 to 144 | 75 to 78 | 136 to 159 |
| Lyrics pane | 132 to 141 | 88 to 94 | 124 to 181 |
| A page, no lyrics | 89 to 131 | 17 to 25 | 27 to 64 |
| Full player, covered | 122 to 123 | 8 to 10 | 10 to 11 |
| Full player, minimized, closed or with the MiniPlayer | 25 to 29 | 10 to 14 | 13 to 17 |
| A page, closed | 20 to 27 | 8 to 22 | 19 to 22 |
| Closed and paused | 2 | | 3 |

Frames at 60 Hz: median 16.7 ms, 95 % within 20 ms. At 240 Hz the nested session misses frames (each has 4.2 ms): median 5.4 to 8.6,
95 % within 12 to 21, no better without the drifting colours. Not measured on the real display.

**The line to the shell.** The companion listens on `shelf-music.sock` in the user's runtime folder (mode 600), and `MusicLink`
(`shell/backend/musiclink.h`) connects while Music runs. `companion/page.js` reports what YouTube Music's page shows (shuffle,
repeat, lyrics, ...); both ends take only known fields with known values, so a page can at most lie about a tick in a menu. Titles
and addresses never go over it. Play, pause, next and the time line go through MPRIS (`Media.music`).

**Unsigned extensions.** The companion isn't signed by Mozilla. Zen has no exception for a single extension, and an autoconfig
file would have to lie inside the Flatpak, so this profile (only this one) starts with the signature check off. The companion's
first act is to switch it on again for everything but itself (`onlySigned` in `api.js`): other unsigned extensions can't be
installed or updated, and one found in the folder is switched off. What stays: a program of yours that can write to the profile
can replace the companion, and one put into the folder runs for a moment at the next start. Such a program could change your
normal browser profile just as well. Web pages can't offer extensions here at all (`xpinstall.enabled`). Zen's block list,
certificate lists and extension updates stay on.

**Themes for the whole page.** `userContent.css` has two parts. *Places* (where things stand) counts under every theme, *Paint*
(colours, corners, letters, blur, movement) is left out as a whole when the theme styles the whole page. New rules go into the part
they belong to; a rule about looks in *Places* would beat themes again. The style sheet notices such a theme without a script: it lays the
theme's text out in a font in which only the words `guide-` and `browse-` have a width, and an animation tied to scrolling sets
`--m-theme: page` when six or more of them overflow the box. `tools/dev/music-theme-font.py` makes the font; with `--count <style.rics>` it says
how often a theme has the words (whole page: 10 and more, others: 0 to 2). It needs scroll-driven animations and style queries, which
Zen 1.28b has. Without them Shelf's paint stays on under every theme, as it was before.

**What goes where.** Google sees what you play, as in any browser. Better Lyrics asks its own servers and those it works with
(lyrics.api.dacubeking.com, unison.betterlyrics.org) for each song, with title, artist, album, length and video number; if you switch translations on,
the lines go to translate.googleapis.com. Its theme store loads from themes.betterlyrics.org and GitHub. Shelf sends nothing.
Song, artist and cover show on the lock screen. `zen.log` holds Zen's messages of the last start, without page addresses.

**Removing it.** Uninstalling `shelf-music` leaves the profile, and with it the Google sign-in. Delete the folder above as well,
or sign out in Music first.

**A Zen update** can rename what the companion or the style sheet refer to. The page keeps working; browser parts may show or
the bar may be missing. Zen's messages of the last start are in `zen.log` in the profile. Tested with Zen 1.28b.

Tests: `tools/tests/test_shelf_music.py`. What hostile pages can do, in real Zen without a network: `tools/dev/music-guard.py`. Logging
out while it plays: `tools/dev/music-logout.py`. The shell's end of the line and the banner: `shell/tests/tst_musiclink.cpp`.
Closing, menus, shortcuts, MiniPlayer, banner, crash and quitting: `MUSIC_SCRIPT=music-app.py tools/dev/music-real.sh`, and with
`MUSIC_LOCK=1` the media keys on a locked screen. The whole app with a real song, steered from the shell: `tools/dev/music-real.sh`.
It waits for the adverts, asks the page through `tools/dev/music-probe.js` (only in the test's copy) whether word-timed lyrics show,
and needs about three minutes. Marionette won't do for lyrics: with it the lyrics servers don't answer.
What it costs, state by state: `MUSIC_SCRIPT=music-cost.py`. What stands beside or on the player capsule:
`MUSIC_SCRIPT=music-strip.py`.
Whole-page themes from Better Lyrics' store: `MUSIC_SCRIPT=music-theme.py MUSIC_THEME=<style.rics> tools/dev/music-real.sh <out>`
compares every page with the theme alone; without `MUSIC_THEME` and with `MUSIC_BEFORE=<an older userContent.css>` it compares Shelf's own
look with that file, pixel by pixel. (Keep `<out>` short: with a long path the Flatpak's sockets don't fit and Zen doesn't start.)
