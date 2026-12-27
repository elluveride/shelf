# Music: how to make it yours

Music is YouTube Music in Zen. Three files give it its look:

| File | What it does | Who changes it |
| --- | --- | --- |
| `lyrics-theme.css` | the lyrics and the full player | you, inside Better Lyrics |
| `userContent.css` | everything else: sidebar, lists, player, panes | Shelf; your theme can overrule it |
| `companion/page.js` | the sidebar's entries, the title, the buttons for Lyrics and Up Next, Music's menus | Shelf |

## What is where

- **Sidebar.** Every entry is a page of YouTube Music: New is its Explore, Radio is "Select a style for your radio", Recently Added
  is the library in the order you chose there last, Made for You is "Mixed for you" (only when you are signed in; a visitor's is empty).
  Your playlists follow below, and + at the heading makes a new one. The account is at the foot, with the settings beside it.
- **Player.** Point at the song to see played and left, thumbs and the song's menu. The cover opens the full player, the cover or
  Escape closes it. The speech bubble opens the lyrics at the right, the list opens Up Next in the same place; the same button closes it.
- **Adverts** are left alone: they play, and their picture stays visible. Only YouTube's own invitations (to sign in, to pay) are hidden.
- **Without `page.js`** (an old companion, a page YouTube has rebuilt) YouTube's own sidebar and buttons are there instead.

## Change your theme

1. In Music, open the lyrics of a song and open Better Lyrics' settings from its button.
2. Go to **Themes** and edit the theme.
3. The lines at the top that start with `$` are the easy part: colours, font, size, blur, spacing. Changes show at once.

Shelf's theme is put there once, before Music's very first start. After that nobody touches it: updates of Shelf never
overwrite your theme. Broke it, or want Shelf's back? Open the theme editor, press the import button, choose
`lyrics-theme.css` (or paste its text), save.

A theme from Better Lyrics' own store replaces this one. Save a copy of yours first.

## Themes from the store

There are two kinds, and Music tells them apart by itself:

- **Themes for the lyrics or the player** (Spotifont, Spotlight ...): they change their part, Shelf's look stays on the rest.
- **Themes for the whole page** (Dynamic Background, Lucid, Apple Music ...): they bring their own colours, corners, letters
  and blur for everything. Shelf then takes its paint off and keeps only the *places*: sidebar, search, player bar, room for
  the red, yellow and green buttons. Such themes are made for YouTube's dark page, so Music is dark then, also on a light desktop.

Is it guessing wrong, or do you want something else? Put one of these into the theme:

```css
:root { --music-page-look: on; }     /* Shelf's paint too, under any theme */
:root { --music-page-look: off; }    /* nothing of Shelf's, only the theme */
```

Hard to read on a very bright cover with Dynamic Background? Write `$bg-brightness: 0.33;` at its top instead of `null`.

## Change the rest of the app from your theme

Put this anywhere in your theme (outside `@lyrics`):

```css
:root {
  --music-accent: hotpink;      /* buttons and icons */
  --music-page: #101018;        /* page */
  --music-sidebar: #181824;     /* sidebar */
  --music-pane-width: 380px;    /* Lyrics and Up Next */
}
```

(With a theme for the whole page these three do nothing, unless you also set `--music-page-look: on`.)

For anything else, write a normal rule and end it with `!important`, for example
`ytmusic-search-box .search-box { border-radius: 4px !important; }`. Without `!important` Shelf's look may win.
Positions and sizes of the big parts (sidebar, search, player bar) are fixed; for those use the switch.

**The switch:** `--music-page-look` in `:root`. `auto` is normal, `off` turns the whole page look off (only the room for the red,
yellow and green buttons stays), `on` keeps all of it under any theme.

## Good to know

- YouTube Music has no light mode. The light look is made here, and follows the system. The player and lyrics are
  always dark, because the album's colours lie behind them.
- Better Lyrics 3.2 draws the lyrics in a new way and reads the `@lyrics` part at the end of the theme. It cannot use
  fonts installed on the computer, so SF Pro turns into its own font there. It can load web fonts with `@import`.
- YouTube has two player bars and gives a visitor one or the other. Both look alike here; the volume slider comes out to the left
  in one and upwards in the other.
- A song started from a list doesn't open the full player, as it does on YouTube's page.
- "Reduce motion" in System Settings switches the app's own movement off. The lyrics' scrolling belongs to Better Lyrics.
- If the app feels slow, set `$drift` to `0s`, `$blur` and `$blur-near` to `0px` and `$back-blur` to `30px`.

## How the theme gets there

`shelf-music` runs `first-theme.py` before Music's very first start. It does nothing once the profile has been used (`prefs.js` or
`storage-sync-v2.sqlite` exists). It writes Firefox's own storage format, so if a later Zen changes that format, Music starts with
Better Lyrics' standard look and the import button above still works.

## For whoever changes the look

Measured after `design/reference-pack/web/27/SPEC-music.md`; compare with `tools/dev/music-reference.py`. After a change:

| Test | What it asks |
| --- | --- |
| `MUSIC_SCRIPT=music-page.py MUSIC_BRIDGE=17821 tools/dev/music-real.sh <out> dark` | presses every control, sends every menu command (YouTube gives visitors one of several variants: `MUSIC_BAR=new` and `old`, `MUSIC_SCROLL=box` and `window`) |
| `MUSIC_SCRIPT=music-strip.py MUSIC_BRIDGE=17821 tools/dev/music-real.sh <out> dark` | nothing beside the capsule and nothing on top of each other in it, 720 to 1400 px wide, every state, adverts' controls in reach (same variants; `MUSIC_PLAIN=1`: without Better Lyrics). Look at its captures too |
| `MUSIC_SCRIPT=music-theme.py MUSIC_THEME=<style.rics> tools/dev/music-real.sh <out> dark` | keeps out of a theme's way; without MUSIC_THEME: our look is complete |
| `tools/dev/music-real.sh <out> light` | a real song with lyrics |
