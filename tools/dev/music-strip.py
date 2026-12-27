#!/usr/bin/env python3
"""Runs inside tools/dev/music-real.sh with MUSIC_SCRIPT=music-strip.py MUSIC_BRIDGE=<free port>: nothing but the capsule may stand in
the strip where the player is, and nothing in it may lie on something else. Every state of the page at widths from 720 to 1400, one bar and one scroll layout a run
(MUSIC_BAR=old|new, MUSIC_SCROLL=window|box), light or dark. MUSIC_PLAIN=1: without Better Lyrics, as after a first start whose download failed. What it finds is named with its place; every state is also captured,
because an eye sees what no rule thought of. Adverts that come by: their picture, words and skip button have to be in reach."""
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

PLAIN = os.environ.get("MUSIC_PLAIN") == "1"
VARIANT = f"{MODE}-{os.environ.get('MUSIC_BAR') or 'any'}-{os.environ.get('MUSIC_SCROLL') or 'any'}{'-plain' if PLAIN else ''}"
WIDTHS = [int(w) for w in os.environ.get("MUSIC_WIDTHS", "720 860 936 1000 1099 1100 1123 1400").split()]

# Everything that paints something in the strip and isn't in the capsule. What scrolls through below it may: the page, the lists and
# the lyrics of the player page. Also the sidebar with its foot. Better Lyrics' small bar may stand beside the capsule in the pane.
STRIP = """
const bar = document.querySelector('ytmusic-app-layout > [slot="player-bar"]'), c = bar.getBoundingClientRect(), W = content.innerWidth, H = content.innerHeight;
const out = [], top = c.top - 1, wide = W >= 1100 && document.documentElement.hasAttribute('shelf-pane');
if (Math.round(c.width) != Math.min(700, Math.round(c.width)) || c.left < 0 || c.right > W || c.bottom > H) out.push('the capsule itself ' + [c.left, c.top, c.right, c.bottom].map(Math.round));
const scrolls = ['ytmusic-app-layout > #content', '#guide-wrapper', '#mini-guide', '#mini-guide-background', 'ytmusic-nav-bar .right-content', '#tab-renderer', '#side-panel ytmusic-player-queue',
  '#side-panel ytmusic-tab-renderer', '#blyrics-wrapper'].join(), own = document.querySelector('ytmusic-player-page');
const clear = v => !v || v == 'transparent' || /, 0\\)$|\\/ 0\\)$/.test(v);
const paints = (e, s) => !clear(s.backgroundColor) || s.backgroundImage != 'none' || (parseFloat(s.borderTopWidth) && !clear(s.borderTopColor)) || s.boxShadow != 'none' || s.backdropFilter != 'none';
for (const e of document.querySelectorAll('ytmusic-app *, body > *')) {
  if (e == bar || bar.contains(e) || e.contains(bar) || e.closest(scrolls)) continue;
  // YouTube's own full player (without Better Lyrics) scrolls as a whole in small windows
  if (own.contains(e) && e != own && own.scrollHeight > own.clientHeight + 40 && !document.querySelector('#blyrics-custom-style')) continue;
  const r = e.getBoundingClientRect();
  if (r.width < 1 || r.height < 1 || r.bottom <= top || r.top >= H || r.right <= 0 || r.left >= W) continue;
  if (!e.checkVisibility({ opacityProperty: true, visibilityProperty: true })) continue;
  const s = getComputedStyle(e), words = [...e.childNodes].some(n => n.nodeType == 3 && n.data.trim());
  if (!(paints(e, s) || words || e.matches('img, svg, video, canvas, input'))) continue;
  const ground = r.top <= c.top - 40 && r.width >= 300 && r.height >= 200;                    // a surface everything lies on, not a thing in the strip
  if (ground && !e.matches('button, a, img, input')) continue;
  if (r.left >= c.left && r.right <= c.right && r.top >= c.top && e.matches('ytmusic-app-layout > #player-bar-background')) continue;
  if (e.closest('.blyrics-dock') && wide && r.left >= c.right + 8 && r.right <= W - 8 && r.bottom <= H - 8) continue;
  out.push(e.tagName.toLowerCase() + (e.id ? '#' + e.id : '') + '.' + String(e.getAttribute('class') || '').replace(/style-scope|ytmusic-[a-z-]+/g, '').trim().split(/\\s+/).slice(0, 2).join('.')
    + ' ' + [r.left, r.top, r.right, r.bottom].map(Math.round));
}
// and inside it: the times and the time line stand clear of every button that can be pressed
for (const t of bar.querySelectorAll('.shelf-elapsed, .shelf-remaining, .ytMusicMiniPlayerProgressBarWrapper, #progress-bar')) {
  const a = t.getBoundingClientRect();
  if (!t.checkVisibility({ opacityProperty: true, visibilityProperty: true }) || a.width < 1) continue;
  for (const b of bar.querySelectorAll('button')) {
    const g = (b.querySelector('svg, yt-icon') || b).getBoundingClientRect();
    if (!t.contains(b) && g.width > 1 && b.checkVisibility({ opacityProperty: true, visibilityProperty: true }) && g.left < a.right - 1 && g.right > a.left + 1 && g.top < a.bottom - 1 && g.bottom > a.top + 1)
      out.push('in the capsule: ' + (t.className || t.id) + ' ' + [a.left, a.top, a.right, a.bottom].map(Math.round) + ' runs into ' + (b.getAttribute('aria-label') || b.className) + ' ' + [g.left, g.top, g.right, g.bottom].map(Math.round));
  }
}
return out.slice(0, 12)"""

# the advert's own parts: what is shown has to be hit by the pointer in its middle
ADVERT = """const p = document.querySelector('#movie_player'); if (!p?.classList.contains('ad-showing')) return null;
const r = p.getBoundingClientRect(), seen = [], hidden = [];
for (const e of p.querySelectorAll('.ytp-skip-ad-button, .ytp-ad-skip-button-modern, .ytp-ad-skip-button, .ytp-preview-ad, .ytp-ad-preview-container, .ytp-ad-visit-advertiser-button, .ytp-visit-advertiser-link, .ytp-ad-badge')) {
  if (e.style.display == 'none' || e.closest('[style*="display: none"]')) continue;
  const b = e.getBoundingClientRect(), name = String(e.className).split(' ')[0];
  if (b.width < 2 || b.height < 2) { hidden.push(name + ' without a size'); continue; }
  const at = document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2);
  (at && (e.contains(at) || at.contains(e)) ? seen : hidden).push(name + ' ' + [b.x, b.y, b.width, b.height].map(Math.round));
}
// the countdown stays below the skip button that takes its place
if (seen.some(x => /skip/.test(x))) for (let i = hidden.length; i--;) if (/preview/.test(hidden[i])) hidden.splice(i, 1);
return { picture: [r.x, r.y, r.width, r.height].map(Math.round), seen, hidden }"""
adverts = {}


def advert(where):
    a = page.ask(ADVERT)
    if a and (where not in adverts):
        adverts[where] = a
        ui.capture(f"strip-{VARIANT}-advert-{where}")
        ui.check(f"advert ({where}): its picture is there and its controls can be pressed", a["picture"][2] > 150 and a["picture"][3] > 80 and not a["hidden"], a)
    return a


def no_advert():
    """Waited for, not touched: adverts_over() presses Skip as soon as YouTube offers it."""
    return adverts_over()


def size(w, h):
    for _ in range(8):
        main_window(20, 40, w, h)
        if page.ask("return [content.innerWidth, content.innerHeight]", where="music.youtube.com") == [w, h]:
            time.sleep(0.8)
            return
    ui.check(f"the window takes {w} x {h}", False)


def state():
    return bridge.send("state")


def player(what):
    """page | lyrics | up-next (panes) | full-lyrics | full-up-next"""
    s = state()
    pane = page.ask("return document.documentElement.getAttribute('shelf-pane')")
    if what == "page":
        if pane:
            bridge.send(pane)
        elif s["fullPlayer"]:
            bridge.send("full-player")
    elif what.startswith("full"):
        if not s["fullPlayer"]:
            bridge.send("full-player")
            time.sleep(1)
        if not state()["upNext" if "up-next" in what else "lyrics"]:
            bridge.send(what[5:])
    else:
        if s["fullPlayer"]:
            bridge.send("full-player")
            time.sleep(1)
            pane = None
        if pane != what:
            bridge.send(what)
    time.sleep(1.6)
    s = state()
    key = "upNext" if "up-next" in what else "lyrics"
    ok = not (s["fullPlayer"] or s["lyrics"] or s["upNext"]) if what == "page" else s[key] and s["fullPlayer"] is what.startswith("full")
    if not ok:
        ui.check(f"the page shows: {what}", False, s)


time.sleep(6)
ui.hold_pointer()
cli()
ui.check("the window is there", wait(lambda: len(windows()) == 1, 60), windows())
page = Probe(PROFILE)


def there():
    try:
        return page.ask("return document.documentElement.hasAttribute('shelf-page') && !!document.querySelector('ytmusic-player-page')")
    except (RuntimeError, TimeoutError):
        return False


ui.check("page.js is at work", wait(there, 90))
if PLAIN:
    page.ask("const { AddonManager } = ChromeUtils.importESModule('resource://gre/modules/AddonManager.sys.mjs'); await (await AddonManager.getAddonByID('betterlyrics@boidu.dev'))?.disable()", where="")
    page.ask("content.location.reload()")
    time.sleep(5)
    ui.check("the page is back", wait(there, 60))
has = wait(lambda: page.ask("return !!document.querySelector('#blyrics-custom-style')"), 3 if PLAIN else 25)
ui.check("Better Lyrics is " + ("off" if PLAIN else "at work"), bool(has) is not PLAIN)
bridge = Bridge(os.environ["MUSIC_BRIDGE"])
time.sleep(3)
kind = page.ask("return [!!document.querySelector('ytmusic-app-layout > ytmusic-miniplayer') ? 'new' : 'old', document.querySelector('ytmusic-app-layout').hasAttribute('is-contained-content-layout-enabled') ? 'box' : 'window']")
wanted = [os.environ.get("MUSIC_BAR") or kind[0], os.environ.get("MUSIC_SCROLL") or kind[1]]
ui.check("YouTube gave the bar and the layout this run is for", kind == wanted, kind)
STATES = ["page", "lyrics", "up-next", "full-lyrics", "full-up-next"]
seen_ad = {}
if advert("full"):              # one advert is enough to look at in every state
    for what in ("page", "lyrics", "up-next", "full-lyrics"):
        if not page.ask(ADVERT):
            break
        player(what)
        advert(what)
ui.check("the adverts end", no_advert())
found = {}
for w in WIDTHS:
    size(w, 640)
    for what in STATES:
        player(what)
        if page.ask(ADVERT):
            advert(what)
            no_advert()
        if what in ("lyrics", "full-lyrics") and not PLAIN:
            wait(lambda: page.ask("return !!document.querySelector('.blyrics-dock')"), 8)
            time.sleep(0.5)
        for pointer in ("away", "on it"):       # some things come with the pointer
            if pointer == "away":
                ui.move(1437, 897, 0.3)
            else:
                b = page.ask("const r = document.querySelector('ytmusic-app-layout > [slot=player-bar]').getBoundingClientRect(); return [r.x + r.width * .45, r.y + 18]")
                ui.move(20 + b[0], 40 + b[1], 0.5)
            bad = page.ask(STRIP)
            if bad:
                found[f"{w} {what} {pointer}"] = bad
            ui.check(f"{w} px, {what}, pointer {pointer}: only the capsule in its strip", not bad, bad)
            if pointer == "away" or w == 1123:
                ui.capture(f"strip-{VARIANT}-{w}-{what}{'' if pointer == 'away' else '-hover'}")
print("info", json.dumps(found), flush=True)

# the check itself: a thing of YouTube's put there is found
page.ask("const e = document.createElement('button'); e.id = 'shelf-test-stray'; e.textContent = 'stray'; e.style = 'position:fixed;right:0;bottom:20px;z-index:9;background:red'; document.querySelector('ytmusic-app').append(e)")
bad = page.ask(STRIP)
ui.check("a stray button there is noticed", any("shelf-test-stray" in x for x in bad), bad)
page.ask("document.querySelector('#shelf-test-stray').remove()")

cli("--quit")
wait(lambda: not windows(), 15)
ui.finish()
