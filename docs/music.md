# Music

YouTube Music in a window of its own, drawn by Zen Browser with every browser part hidden, with the Better Lyrics extension.
The Dock and Spotlight start `shelf-music`:

| Command | Does |
|---|---|
| `shelf-music` | opens Music, or brings its window forward |
| `shelf-music --lyrics` | Better Lyrics' settings and theme editor in a small window |
| `shelf-music --home`, `--back` | back to YouTube Music, one page back |
| `shelf-music --quit` | quits |

## First start

1. Open Music. The first start downloads Better Lyrics from addons.mozilla.org (1.6 MB, checked against Mozilla's checksum).
   Without internet Music opens anyway and the next start tries again.
2. Click Sign in and sign in to Google once. Music has its own cookies, so being signed in in Zen doesn't count here.

Zen updates Better Lyrics. If you remove it, it stays removed; delete `shelf-music.json` in the profile to get it back.

## Using it

- Red light, Cmd+W: puts the window away in the Dock, the music goes on. Cmd+Q and the Dock's Quit end it.
- Empty parts of the page's top row move the window.
- Cmd+, opens the lyrics settings. Cmd+[ and Cmd+] go back and forward.
- On every page that isn't YouTube Music (sign-in, Better Lyrics' theme gallery) a bar at the top shows the address and
  "Back to Music". Cmd+Shift+H and `shelf-music --home` do the same.
- Links to other sites open in the default browser. Google's sign-in, and the sign-in server of a school account it leads to,
  stay in the window.

## How it works

| Where | What |
|---|---|
| `tools/shelf-music` | profile, Better Lyrics, start, one instance |
| `session/music/user.js` | preferences: a marked block in the profile's `user.js`; lines outside it stay |
| `session/music/userChrome.css` | hides the browser; the traffic lights come from `session/zen/userChrome.css` |
| `session/music/userContent.css` | the look of the page |
| `session/music/lyrics-theme.css` | the lyrics theme Better Lyrics starts with; his from then on (`session/music/README.md`) |
| `session/music/companion/` | an extension with access to Zen's own window: links, closing, keys, the bar, commands |

The profile is `~/.var/app/app.zen_browser.zen/shelf-music` (Flatpak) or `~/.local/share/shelf/music` (Zen from a package). The
normal Zen profiles are never read or changed. Deleting the folder resets Music, sign-in included.

**Window id.** KWin 6.8 only lets a Flatpak use window ids that begin with its own, so that no app can pass for another. Music's
windows are therefore `app.zen_browser.zen.org.shelf.music`, and `org.shelf.music` with a Zen from a package. The desktop file
is `org.shelf.music` and names the long id as its `StartupWMClass`.

**Unsigned extensions.** The companion isn't signed by Mozilla, so this profile (only this one) accepts unsigned extensions
and extension experiments. The launcher installs nothing but the companion and the checked Better Lyrics; don't add extensions
from unknown places to this profile.

**A Zen update** can rename what the companion or the style sheet refer to. The page keeps working; browser parts may show or
the bar may be missing. Zen's messages of the last start are in `zen.log` in the profile. Tested with Zen 1.28b.

Tests: `tools/tests/test_shelf_music.py`. The whole app with a real song, steered from the shell: `tools/dev/music-real.sh`.
It waits for the adverts, asks the page through `tools/dev/music-probe.js` (only in the test's copy) whether word-timed lyrics show,
and needs about three minutes. Marionette won't do for lyrics: with it the lyrics servers don't answer.

