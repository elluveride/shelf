# Music: how to make it yours

Music is YouTube Music in Zen. Two files give it its look:

| File | What it does | Who changes it |
| --- | --- | --- |
| `lyrics-theme.css` | the lyrics and the player page | you, inside Better Lyrics |
| `userContent.css` | everything else: sidebar, lists, player bar | Shelf; your theme can overrule it |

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
- YouTube has two player bars and gives a visitor one or the other. Both look alike here; the first has no volume slider in
  small windows but a small arrow that opens it.
- "Reduce motion" in System Settings switches the app's own movement off. The lyrics' scrolling belongs to Better Lyrics.
- If the app feels slow, set `$blur` and `$blur-near` to `0px` and `$back-blur` to `30px`.

## How the theme gets there

`shelf-music` runs `first-theme.py` before Music's very first start. It does nothing once the profile has been used (`prefs.js` or
`storage-sync-v2.sqlite` exists). It writes Firefox's own storage format, so if a later Zen changes that format, Music starts with
Better Lyrics' standard look and the import button above still works.
