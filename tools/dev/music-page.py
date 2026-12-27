#!/usr/bin/env python3
"""Runs inside tools/dev/music-real.sh with MUSIC_SCRIPT=music-page.py MUSIC_BRIDGE=<free port>: every control of Music's page
(session/music/companion/page.js and userContent.css) is pressed with the pointer, then every command of the menus is sent, and
YouTube is asked whether it did its job. MUSIC_BAR=new|old, MUSIC_SCROLL=box|window: which of YouTube's variants. Signed out; what only a
signed-in visitor has (playlists in the sidebar) is shown with made-up entries."""
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import uidrive as ui  # noqa: E402

sys.argv = [sys.argv[0], sys.argv[1]]
src = open(f"{HERE}/music-real.py", encoding="utf-8").read()
exec(compile(src[:src.index("\ntime.sleep(6)\n")], "music-real.py", "exec"))   # its helpers only
from music_probe import Bridge  # noqa: E402

BROWSE_ID = "document.querySelector('ytmusic-app').wrappedJSObject.getState().navigation.mainContent?.endpoint?.data?.browseId"
QUEUE = "document.querySelector('ytmusic-app').wrappedJSObject.getState().queue"
KEYS_OF_STATE = {"signedIn", "page", "shuffle", "repeat", "liked", "lyrics", "upNext", "volume", "fullPlayer"}
SIDEBAR = [("Home", "FEmusic_home"), ("New", "FEmusic_explore"), ("Radio", "FEmusic_radio_builder"), ("Recently Added", "FEmusic_library_landing"),
           ("Artists", "FEmusic_library_corpus_track_artists"), ("Albums", "FEmusic_liked_albums"), ("Songs", "FEmusic_liked_videos"),
           ("All Playlists", "FEmusic_liked_playlists")]
TITLES = {"All Playlists": "Playlists"}


def cls(old, new):
    return new if NEW else old


def press(selector, settle=1.0, text=None):
    at = page.place(selector, text)
    if at:
        tap(at, settle)
    return bool(at)


def hover(selector, settle=0.6):
    at = page.place(selector)
    x, y = map(float, ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music") && w.caption == "Music") '
                                 'print(w.frameGeometry.x + " " + w.frameGeometry.y)').split())
    ui.move(x + at[0], y + at[1], settle)


def away():
    ui.move(1437, 897, 0.4)


def state():
    return bridge.send("state")


def is_open():
    return page.ask("return document.querySelector('ytmusic-app-layout').hasAttribute('player-page-open')")


def pane():
    return page.ask("""const p = document.documentElement.getAttribute('shelf-pane'), r = document.querySelector('ytmusic-player-page').getBoundingClientRect();
        return p && document.querySelector('ytmusic-app-layout').hasAttribute('player-page-open') ? [p, Math.round(r.x), Math.round(r.width), content.innerWidth] : null""")


def now():
    return page.ask("return document.querySelector('ytmusic-player video').currentTime")


# the page scrolls the window or, for some visitors, a box of its own
SCROLLER = "(document.querySelector('ytmusic-app-layout[is-contained-content-layout-enabled] > #content') ?? document.documentElement)"
SCROLLED = """return [content.scrollY, document.documentElement.scrollHeight, content.innerHeight, getComputedStyle(document.documentElement).overflow, getComputedStyle(document.body).overflow,
    [...document.querySelectorAll('*')].filter(e => e.scrollTop > 0).map(e => e.tagName + '#' + e.id + ' ' + Math.round(e.scrollTop))]"""


def shot(name):
    away()
    ui.capture(f"{MODE}-{cls('old', 'new')}-{name}")


time.sleep(6)
ui.hold_pointer()
cli()
ui.check("the window is there", wait(lambda: len(windows()) == 1, 60), windows())
page = Probe(PROFILE)


def size(w, h):
    """Zen puts its window where it was the last time, now and then after we did."""
    for _ in range(8):
        main_window(100, 40, w, h)
        if page.ask("return [content.innerWidth, content.innerHeight]", where="music.youtube.com") == [w, h]:
            return True
    return False


def there():
    try:
        return page.ask("return document.documentElement.hasAttribute('shelf-page') && !!document.querySelector('video')")
    except (RuntimeError, TimeoutError):
        return False


ui.check("page.js is at work", wait(there, 90))
ui.check("the window has the size of Apple's picture", size(1123, 713))
bridge = Bridge(os.environ["MUSIC_BRIDGE"])
NEW = page.ask("return !!document.querySelector('ytmusic-app-layout > ytmusic-miniplayer')")
print("info YouTube gave the", cls("old", "new"), "player bar", flush=True)
time.sleep(6)
if page.ask("return !!document.querySelector('.ad-showing')"):
    ui.check("an advert keeps its picture", page.ask("const r = document.querySelector('#movie_player').getBoundingClientRect(); return r.width > 200 && r.height > 100"))
ui.check("the adverts end", adverts_over())
time.sleep(3)
s = state()
ui.check("page.js tells its state and nothing else", set(s) == KEYS_OF_STATE and s["signedIn"] is False and s["volume"] == 100 and s["fullPlayer"] is True, s)
shot("1-full-player")

# the whole window and back
ART = cls(".toggle-player-page-button", ".ytmusicTrackInfoThumbnailWrapper")
press(ART, 2)
ui.check("a click on the cover closes the full player", not is_open() and state()["fullPlayer"] is False)
press(ART, 2)
ui.check("and opens it", is_open() and state()["fullPlayer"] is True)
ui.key(ui.ESC, 2)
ui.check("Escape closes it", not is_open())

# the sidebar
for label, want in SIDEBAR:
    press(".shelf-nav:not(.shelf-narrow) .shelf-item", 0.5, label)
    ok = wait(lambda: page.ask(f"return {BROWSE_ID}") == want, 12)
    time.sleep(0.8)
    got = page.ask("return [document.querySelector('.shelf-title > span').textContent, document.querySelector('.shelf-nav:not(.shelf-narrow) [aria-current]')?.textContent]")
    ui.check(f"sidebar: {label}", ok and got == [TITLES.get(label, label), label], got)
    if label == "Albums":
        shot("2-albums")
ui.check("the sidebar's own pages have no arrow back", page.place(".shelf-back") is None)
press(".shelf-nav:not(.shelf-narrow) .shelf-item", 4, "New")
press("#browse-page ytmusic-navigation-button-renderer button", 4)
below = page.ask(f"return {BROWSE_ID}")
arrow = press(".shelf-back", 3)
ui.check("a page below them has one, and it goes back", below != "FEmusic_explore" and arrow and page.ask(f"return {BROWSE_ID}") == "FEmusic_explore", (below, arrow, page.ask(f"return {BROWSE_ID}")))
ui.check("no Made for You for a visitor", page.place(".shelf-nav:not(.shelf-narrow) .shelf-item", "Made for You") is None)
press(".shelf-nav:not(.shelf-narrow) .shelf-item", 1, "Search")
ui.check("Search puts the cursor into the field", page.ask("return document.activeElement.matches('ytmusic-search-box input')"))
ui.type_text("queen")
ui.key(ui.RETURN, 4)
ui.check("and searches", state()["page"] == "search" and page.ask("return document.querySelector('.shelf-title > span').textContent") == "Search", state())
shot("3-search")
started = page.ask("return document.querySelector('ytmusic-player video').src")
play = page.place("ytmusic-search-page ytmusic-responsive-list-item-renderer ytmusic-play-button-renderer")
if play:
    tap(play, 5)
    ui.check("a song started from a list: the page stays", not is_open() and state()["fullPlayer"] is False and state()["page"] == "search", state())
    ui.check("and it plays", wait(lambda: page.ask("return document.querySelector('ytmusic-player video').src") != started, 20))
    adverts_over()
press(".shelf-nav:not(.shelf-narrow) .shelf-item", 4, "New")

# YouTube's name and promotions
seen = page.ask("""return [...document.querySelectorAll('ytmusic-logo, img.logo, ytmusic-mealbar-promo-renderer, ytmusic-statement-banner-renderer, ytmusic-guide-signin-promo-renderer, [href*="music_premium"]')]
    .filter(e => e.checkVisibility({ opacityProperty: true, visibilityProperty: true }) && e.getBoundingClientRect().width).map(e => e.tagName)""")
ui.check("no YouTube logo and no promotion in the window", not seen, seen)

# the capsule
B = {"shuffle": cls(".right-controls-buttons .shuffle", ".ytmusicPlayerControlsShuffleButton"), "previous": cls(".previous-button", ".ytmusicPlayerControlsPreviousButton"),
     "play": cls(".play-pause-button", ".ytmusicPlayerControlsPlayPauseButton"), "next": cls(".next-button", ".ytmusicPlayerControlsNextButton"),
     "repeat": cls(".right-controls-buttons .repeat", ".ytmusicPlayerControlsRepeatButton"), "volume": cls("ytmusic-player-bar .volume", ".ytMusicMiniPlayerMuteButton"),
     "line": cls("ytmusic-player-bar > #progress-bar", ".ytMusicMiniPlayerProgressBarWrapper"), "title": cls("ytmusic-player-bar .title", ".ytmusicTrackInfoTitle")}
was = prop("PlaybackStatus")
press(B["play"], 2)
one = prop("PlaybackStatus")
press(B["play"], 2)
ui.check("play and pause", {was, one} == {"Playing", "Paused"} and prop("PlaybackStatus") == was, (was, one))
first = song()[0]
press(B["next"], 3)
ui.check("next", wait(lambda: song()[0] not in (first, None), 40), (first, song()[0]))
adverts_over()
time.sleep(2)
press(B["previous"], 3)
ui.check("previous", wait(lambda: song()[0] == first, 40), song()[0])
adverts_over()
time.sleep(1)
order = page.ask(f"return JSON.stringify({QUEUE}.items.length)")
press(B["shuffle"], 2)
ui.check("shuffle", state()["shuffle"] is True, (order, state()["shuffle"]))
press(B["shuffle"], 2)
ui.check("shuffle off again", state()["shuffle"] is False, state()["shuffle"])
modes = []
for _ in range(3):
    press(B["repeat"], 1.2)
    modes.append((page.ask(f"return {QUEUE}.repeatMode"), state()["repeat"]))
ui.check("repeat: all, one, off", modes == [("ALL", "all"), ("ONE", "one"), ("NONE", "off")], modes)

hover(B["title"])
times = page.ask("""return ['.shelf-elapsed', '.shelf-remaining'].map(s => { const e = document.querySelector(s); return [e.textContent, getComputedStyle(e).opacity] })""")
ui.capture(f"{MODE}-{cls('old', 'new')}-4-hover")
ui.check("played and left show under the pointer", all(o == "1" and ":" in t for t, o in times) and times[1][0].startswith("-"), times)
press(cls("ytmusic-player-bar .menu button", ".ytMusicMiniPlayerMenuButton button"), 1.5)
MENU = "ytmusic-menu-popup-renderer, .ytContextualSheetLayoutHost, yt-sheet-view-model"
ui.check("the song's menu opens", page.place(MENU))
ui.key(ui.ESC, 1)
ui.check("Escape closes only that", page.place(MENU) is None and not is_open())
length = page.ask("return document.querySelector('ytmusic-player video').duration")
line = page.ask("const r = document.querySelector('%s').getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]" % B["line"])
tap(line, 1.5)
ui.check("a click on the middle of the time line goes to the middle", abs(now() - length / 2) < length * 0.05, (now(), length))

hover(B["volume"], 1)
slider = page.place(cls("ytmusic-player-bar #volume-slider", ".ytMusicMiniPlayerVolumePopup input"))
ui.check("the volume slider comes out", slider)
if slider:
    tap(slider, 1)
    ui.check("a click on its middle", 30 <= state()["volume"] <= 70, state()["volume"])
    ui.capture(f"{MODE}-{cls('old', 'new')}-5-volume")
away()
press(B["volume"], 1)
ui.check("a click on the loudspeaker is silence", page.ask("return document.querySelector('ytmusic-player video').muted || document.documentElement.getAttribute('shelf-volume') == '0'"))
press(B["volume"], 1)
bridge.send("volume-up")
away()

# the pane
press(".shelf-lyrics", 2)
p = pane()
ui.check("Lyrics opens the pane at the right", p == ["lyrics", 803, 320, 1123] and state()["lyrics"] is True and state()["fullPlayer"] is False, p)
wait(lambda: lyrics()["lines"] and lyrics()["sync"] not in ("", "none"), 60)
ly = lyrics()
ui.check("with timed lines", ly["lines"] > 10 and ly["shown"] >= 3, (ly["lines"], ly["shown"], ly["sync"]))
if ly["sync"] not in ("", "none"):
    wait(lambda: lyrics()["now"] >= 0, 60)
    ly = lyrics()
    looks = page.ask("""const all = [...document.querySelectorAll('.blyrics--line')], n = all.findIndex(l => l.classList.contains('blyrics--active'));
        return [n, n - 1, n + 5].map(i => { const e = all[i]; return e ? [getComputedStyle(e).fontWeight, getComputedStyle(e).filter, e.getBoundingClientRect().height > 0] : null })""")
    blur = lambda f: float(f[5:-3]) if f.startswith("blur(") else 0
    ui.check("the sung line stands out", looks[0] and int(looks[0][0]) >= 700 and blur(looks[0][1]) < 0.1 and "blur" in (looks[2] or ["", "blur"])[1], looks)
    want = max(ly["now"], 0) + 2
    tap(page.ask("const r = document.querySelectorAll('.blyrics--line')[%d].getBoundingClientRect(); return [r.x + 30, r.y + 12]" % want), 1.5)
    ui.check("a click on a line goes there", -1 < now() - ly["at"][want] < 4, (ly["at"][want], now()))
shot("6-lyrics")
press(".shelf-nav:not(.shelf-narrow) .shelf-item", 4, "Home")
ui.check("the pane stays when the page changes", (pane() or [0])[0] == "lyrics" and state()["page"] == "home", (pane(), state()["page"]))
# Home is still being loaded for a moment
ui.check("and the page beside it can be scrolled", wait(lambda: page.ask(f"{SCROLLER}.scrollTo(0, 300); await new Promise(r => content.setTimeout(r, 300)); return {SCROLLER}.scrollTop") > 200, 15), page.ask(SCROLLED))
page.ask(f"{SCROLLER}.scrollTo(0, 0)")
time.sleep(1)
ui.move(330, 560)
ui.pointer("wheel", 15, 8, 30)
ui.check("with the wheel too", wait(lambda: page.ask(f"return {SCROLLER}.scrollTop") > 50, 8))
page.ask(f"{SCROLLER}.scrollTo(0, 0)")
ui.check("the page runs on below the capsule", page.ask("const c = document.querySelector('ytmusic-app-layout > #content').getBoundingClientRect(); return c.bottom >= content.innerHeight || document.documentElement.scrollHeight > content.innerHeight"))
press(".shelf-up-next", 2)
ui.check("Up Next in the same place", (pane() or [0])[:2] == ["up-next", 803] and state()["upNext"] is True and state()["lyrics"] is False, pane())
shot("7-up-next")
before = song()[0]
row = page.ask("""const r = [...document.querySelectorAll('ytmusic-player-queue-item:not([selected]) ytmusic-play-button-renderer')].map(e => e.getBoundingClientRect())
    .find(r => r.width && r.top > 260 && r.bottom < content.innerHeight - 100); return r ? [r.x + r.width / 2, r.y + r.height / 2] : null""")
if row:
    tap(row, 4)
    ui.check("a song in Up Next plays", wait(lambda: song()[0] not in (before, None), 40), (before, song()[0]))
    adverts_over()
press(".shelf-up-next", 1.5)
ui.check("the same button closes the pane", pane() is None and not is_open())
adverts_over()
press(".shelf-lyrics", 1.5)
press(ART, 2)
ui.check("the cover makes the pane the whole window", pane() is None and is_open() and state()["fullPlayer"] is True)
press(".shelf-up-next", 1.5)
ui.check("there the buttons change what stands beside the cover", state()["upNext"] is True and state()["fullPlayer"] is True)
press(ART, 2)

# the sidebar's foot
press("ytmusic-nav-bar #menu-button", 1.5)
ui.check("YouTube Music's settings menu opens from the sidebar's foot", page.place("ytmusic-popup-container tp-yt-iron-dropdown ytmusic-menu-popup-renderer, ytmusic-popup-container tp-yt-iron-dropdown ytmusic-multi-page-menu-renderer"))
shot("8-foot")
ui.key(ui.ESC, 1)
at = page.ask("const e = document.querySelector('.sign-in-link'), r = e.getBoundingClientRect(); return [new URL(e.href).host, r.x, r.y, content.innerHeight]")
ui.check("Sign in stands there and leads to Google", at[0] == "accounts.google.com" and at[1] < 30 and at[2] > at[3] - 64, at)   # not pressed: nobody signs in in a test

# Music's menus
for command, want in {"lyrics": {"lyrics": True}, "up-next": {"upNext": True}, "full-player": {"fullPlayer": True}, "go:new": {"page": "explore", "fullPlayer": False},
                      "go:radio": {"page": "other"}, "go:recently-added": {"page": "library"}, "go:artists": {"page": "library"}, "go:albums": {"page": "library"},
                      "go:songs": {"page": "library"}, "go:playlists": {"page": "library"}, "go:home": {"page": "home"}, "shuffle": {"shuffle": True}, "repeat": {"repeat": "all"}}.items():
    bridge.send(command)
    ok = wait(lambda: want.items() <= state().items(), 12)
    ui.check(f"command {command}", ok, {k: state()[k] for k in want})
quiet = state()["volume"]
bridge.send("volume-down")
down = state()["volume"]
bridge.send("volume-up")
ui.check("commands volume-down, volume-up", down == max(0, quiet - 10) and state()["volume"] == down + 10, (quiet, down, state()["volume"]))
bridge.send("search")
ui.check("command search", page.ask("return document.activeElement.matches('ytmusic-search-box input')"))
ui.key(ui.ESC, 0.5)
page.ask("document.activeElement.blur()")
bridge.send("current-song")
time.sleep(3)
ui.check("command current-song: its album, or its place in Up Next", state()["upNext"] is True or state()["page"] == "other", state())
bridge.send("like")
time.sleep(1.5)
ui.check("command like: a visitor stays without", state()["liked"] in (False, None), state()["liked"])
ui.key(ui.ESC, 1)
for bad in ("constructor", "__proto__", "go:nowhere", "toString"):
    ui.check(f"no such command: {bad}", set(bridge.send(bad)) == KEYS_OF_STATE)
ui.check("changes were sent without being asked for", len(bridge.states) > 10 and all(set(m) == {"shelfState"} and set(m["shelfState"]) == KEYS_OF_STATE for m in bridge.states), len(bridge.states))

# playlists: made-up entries in YouTube's own list
if pane():
    bridge.send(pane()[0])
    time.sleep(1)
page.ask("""const g = document.querySelector('#guide-wrapper ytmusic-guide-renderer').wrappedJSObject, d = JSON.parse(JSON.stringify(g.data));
    const e = (t, s, id = 'VLPLshelf-test-' + t.length) => ({ guideEntryRenderer: { navigationEndpoint: { browseEndpoint: { browseId: id } }, formattedTitle: { runs: [{ text: t }] },
        formattedSubtitle: { runs: [{ text: s }] }, accessibility: { accessibilityData: { label: t } } } });
    d.items = d.items.filter(i => i.guideSectionRenderer).slice(0, 1);
    d.items.push({ guideSectionRenderer: { items: [e('Liked Music', 'Auto playlist'), e('A playlist with a name that is much longer than the sidebar', 'Somebody'), e('Classical Music', 'Somebody', 'VLRDCLAK5uy_lJ8xZWiZj2GCw7MArjakb6b0zfvqwldps')] } });
    g.data = Components.utils.cloneInto(d, content);""")
time.sleep(1.5)
rows = page.ask("""return [...document.querySelectorAll('#guide-wrapper ytmusic-guide-entry-renderer:not([is-primary]) tp-yt-paper-item')].map(e => { const r = e.getBoundingClientRect(), t = e.querySelector('.title').getBoundingClientRect();
    return [Math.round(r.x), Math.round(r.width), Math.round(r.height), Math.round(t.x), t.right <= 200] })""")
ui.check("playlists stand in rows like the entries above", len(rows) == 3 and all(r == [10, 180, 32, 55, True] for r in rows), rows)
shot("9-playlists")
press("#guide-wrapper ytmusic-guide-entry-renderer:not([is-primary]) .title", 4, "Classical Music")
ui.check("a playlist opens, with its own name as the title", str(page.ask(f"return {BROWSE_ID}")).startswith("VL") and page.ask("return document.querySelector('.shelf-title > span').textContent.length") > 2)
on = page.ask("return [...document.querySelectorAll('#guide-wrapper ytmusic-guide-entry-renderer[active]:not([is-primary]) .title')].map(e => e.textContent.trim())")
ui.check("... and only that one is selected", on == ["Classical Music"], on)
shot("9-playlist")

# small windows
HIT = """const bad = []; for (const e of document.querySelectorAll('.shelf-item, .shelf-pane-button, ytmusic-nav-bar .search-button, %s')) { const r = e.getBoundingClientRect();
    if (!r.width || !e.checkVisibility({ opacityProperty: true, visibilityProperty: true })) continue; const t = document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2);
    if (r.right > content.innerWidth || r.bottom > content.innerHeight || !t || !(e.contains(t) || t.contains(e))) bad.push([e.className, Math.round(r.x), Math.round(r.y)]) } return bad""" % ", ".join(B[k] for k in ("shuffle", "previous", "play", "next", "repeat", "volume"))
for width in (1000, 860, 720):
    size(width, 620)
    time.sleep(1)
    away()
    bad = page.ask(HIT)
    ui.check(f"{width} px: every button can be reached", not bad, bad)
    shot(f"10-{width}")
    press(".shelf-lyrics", 2)
    p = pane()
    ui.check(f"{width} px: the pane takes the page's place", p and p[0] == "lyrics" and p[1] + p[2] == width and p[1] in (88, 200), p)
    shot(f"10-{width}-lyrics")
    press(".shelf-lyrics", 1.5)
press("#mini-guide .shelf-item[data-place='new']", 3)
ui.check("the folded sidebar's icons work", state()["page"] == "explore", state()["page"])

cli("--quit")
wait(lambda: not windows(), 15)
ui.finish()
