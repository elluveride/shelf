#!/usr/bin/env python3
"""Runs inside tools/dev/music-real.sh with MUSIC_SCRIPT=music-theme.py: does the page look keep out of the way of a theme?

MUSIC_THEME=<style.rics or .css of a theme from Better Lyrics' store>: every page in several widths, once with the theme alone
(--music-page-look: off) and once with ours. For a theme that styles the whole page nothing visible may differ in colour,
background, corners, letters or blur except on the player capsule (OURS), the buttons and fields must be reachable, and the
capsule's letters readable over a white page. The theme is asked for at the end again: Shelf's own is put back while Music runs.
Without MUSIC_THEME: Shelf's lyrics theme, so the look must be complete.
MUSIC_BEFORE=<an older userContent.css>: without a whole-page theme, does every page look the same as with that one, pixel by pixel?
MUSIC_PAGES=home,queue: only these (home explore album playlist artist search queue lyrics full).  MUSIC_WIDTHS=1400,720"""
import importlib.util
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import uidrive as ui  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

THEME, BEFORE = os.environ.get("MUSIC_THEME"), os.environ.get("MUSIC_BEFORE")
WIDTHS = [int(w) for w in os.environ.get("MUSIC_WIDTHS", "1400,1000,860,720").split(",")]
BROWSE = {"home": {"browseId": "FEmusic_home"}, "explore": {"browseId": "FEmusic_explore"}, "album": {"browseId": "MPREb_dcYZhAh5urI"},
          "playlist": {"browseId": "VLRDCLAK5uy_lJ8xZWiZj2GCw7MArjakb6b0zfvqwldps"}, "artist": {"browseId": "UCuAXFkgsw1L7xaCfnd5JJOw"},
          "search": {"query": "queen"}}
PAGES = os.environ.get("MUSIC_PAGES", ",".join([*BROWSE, "queue", "lyrics", "full"])).split(",")
sys.argv = [sys.argv[0], sys.argv[1]]
src = open(f"{HERE}/music-real.py", encoding="utf-8").read()
exec(compile(src[:src.index("\ntime.sleep(6)\n")], "music-real.py", "exec"))   # its helpers only
spec = importlib.util.spec_from_file_location("words", f"{HERE}/music-theme-font.py")
words = importlib.util.module_from_spec(spec)
spec.loader.exec_module(words)
SHELFS = f"{HERE}/../../session/music/lyrics-theme.css"
WHOLE = bool(THEME) and words.count(open(THEME, encoding="utf-8").read()) > 5
WX, WY = 20, 28
NAME = os.path.basename(os.path.dirname(os.path.realpath(THEME))) if THEME else "shelf"

PAINT = """const P = ['color', 'backgroundColor', 'backgroundImage', 'backdropFilter', 'filter', 'opacity', 'borderTopLeftRadius', 'borderBottomRightRadius',
    'borderTopColor', 'boxShadow', 'fontFamily', 'fontWeight', 'fontSize', 'fill', 'textTransform', 'colorScheme'];
const OURS = [['[slot="player-bar"], #player-bar-background', ['borderTopLeftRadius', 'borderBottomRightRadius', 'boxShadow']],
              ['#volume-slider', ['backgroundColor', 'borderTopLeftRadius', 'borderBottomRightRadius']]];
const out = {}; let n = 0;
for (const e of document.querySelectorAll('body, body *')) {
  if (!e.hasAttribute('data-t')) e.setAttribute('data-t', document.documentElement.dataset.n = 1 + +(document.documentElement.dataset.n || 0));
  const r = e.getBoundingClientRect();
  if (e.matches('script, style') || !r.width || !r.height || r.bottom < 0 || r.right < 0 || r.top > content.innerHeight || r.left > content.innerWidth) continue;
  if (e.closest('.blyrics-container, .html5-video-player') || !e.checkVisibility({ opacityProperty: true, visibilityProperty: true })) continue;
  for (const p of ['', '::before', '::after']) {
    const s = getComputedStyle(e, p || null);
    if (p && (s.content == 'none' || s.content == 'normal' || e.matches('ytmusic-app'))) continue;
    const letters = e.matches('input, yt-icon, svg') || [...e.childNodes].some(x => x.nodeType == 3 && x.data.trim());
    const o = { is: e.tagName.toLowerCase() + (e.id ? '#' + e.id : '') + ' ' + (e.getAttribute('class') || '').replace(/style-scope|yt\\S*-\\S*/g, '').trim() + p };
    for (const q of P) {
      if (!letters && ['color', 'fontFamily', 'fontWeight', 'fontSize', 'textTransform'].includes(q)) continue;
      if (q == 'fill' && !e.matches('path') || q == 'borderTopColor' && s.borderTopWidth == '0px') continue;
      if (OURS.some(([sel, props]) => e.matches(sel) && props.includes(q))) continue;
      o[q] = s[q];
    }
    out[e.dataset.t + p] = o;
  }
}
return out;"""
LETTERS = """const out = []; const walk = document.createTreeWalker(document.querySelector('%s'), 4);
while (walk.nextNode()) { const e = walk.currentNode.parentElement; if (!walk.currentNode.data.trim() || !e.checkVisibility({ opacityProperty: true, visibilityProperty: true })) continue;
  const g = document.createRange(); g.selectNodeContents(walk.currentNode); const r = g.getBoundingClientRect();
  if (r.width < 4 || r.height < 4 || r.left < 0 || r.right > content.innerWidth || r.top < 0 || r.bottom > content.innerHeight) continue;
  const box = e.closest('.content-info-wrapper, .ytmusicTrackInfoContentInfoWrapper')?.getBoundingClientRect();
  out.push([walk.currentNode.data.trim().slice(0, 30), [r.x, r.y, box ? Math.min(r.right, box.right) : r.right, r.bottom], getComputedStyle(e).color]); }
return out;"""


def style(css, name="t-look"):
    """A style sheet of the page's own, as a theme would bring it."""
    page.ask("""let s = document.getElementById(%s); if (!s) { s = document.createElement('style'); s.id = %s; document.body.append(s); }
        s.textContent = %s; await new Promise(r => content.setTimeout(r, 900));""" % (*[json.dumps(name)] * 2, json.dumps(css)))


def look(how):
    style(f":root {{ --music-page-look: {how} !important; }}" if how else "")


def user_sheet(path):
    """Puts a userContent.css in place of the one before, while Music runs."""
    page.ask("""const C = Components.classes, I = Components.interfaces, P = Services.prefs;
        const sss = C['@mozilla.org/content/style-sheet-service;1'].getService(I.nsIStyleSheetService), old = P.getStringPref('t.sheet', '');
        const u = 'data:text/css;charset=utf-8,' + encodeURIComponent(%s);
        sss.loadAndRegisterSheet(Services.io.newURI(u), sss.USER_SHEET);
        if (old) sss.unregisterSheet(Services.io.newURI(old), sss.USER_SHEET);
        P.setStringPref('t.sheet', u);""" % json.dumps(open(path, encoding="utf-8").read()), where="")
    time.sleep(1.5)


def noticed():
    return page.ask("return getComputedStyle(document.body).getPropertyValue('--m-theme')") == "page"


def go(endpoint):
    page.ask("""const app = document.querySelector('ytmusic-app');
        app.dispatchEvent(new content.CustomEvent('yt-navigate', { bubbles: true, composed: true, detail: Components.utils.cloneInto({ endpoint: %s }, content) }));"""
             % json.dumps({"browseEndpoint" if "browseId" in endpoint else "searchEndpoint": endpoint}))
    time.sleep(5)


def player(opened):
    """An advert that has just begun swallows the click, so more than once."""
    def there():
        return page.ask("return document.querySelector('ytmusic-app-layout').hasAttribute('player-page-open')") == opened
    for _ in range(6):
        if there():
            return True
        adverts_over(60)
        at = page.place(".toggle-player-page-button, .ytmusicMiniPlayerTogglePlayerPageButton, .ytmusicTrackInfoThumbnailWrapper, .ytmusicTrackInfoContentInfoWrapper")   # the last two: the new bar has no such button
        if at:
            tap(at)
        wait(there, 6)
        time.sleep(1)
    return there()


def tab(name):
    at = page.place("tp-yt-paper-tab", name) or page.place("tp-yt-paper-tab", name.upper())
    if at:
        tap(at, 2.5)
    return bool(at)


def show(what):
    if what in BROWSE:
        ok = player(False)
        go(BROWSE[what])
        return ok
    ok = player(True) and tab("Lyrics" if what == "lyrics" else "Up next")
    if what == "lyrics":
        wait(lambda: lyrics()["lines"] > 5, 60)
    if what == "full":
        ui.key(33, 3)   # F
        ok = ok and page.ask("return document.querySelector('ytmusic-app-layout').hasAttribute('player-fullscreened')")
    return ok


def still():
    page.ask("document.querySelector('video').pause()")
    ui.move(1437, 897, 1)


def lum(c):
    f = [v / 255 / 12.92 if v / 255 <= 0.03928 else ((v / 255 + 0.055) / 1.055) ** 2.4 for v in c[:3]]
    return 0.2126 * f[0] + 0.7152 * f[1] + 0.0722 * f[2]


def contrast(root, name):
    """The worst text in `root`: [ratio, text]. Its letters are hidden for a moment to see what lies behind them; the brightest and
    darkest hundredth there don't count."""
    found = page.ask(LETTERS % root)
    style("* { color: transparent !important; -webkit-text-fill-color: transparent !important; text-shadow: none !important; }", "t-letters")
    im = Image.open(ui.capture(name)).convert("RGB")
    style("", "t-letters")
    worst = [99, "", 0]
    for text, (x0, y0, x1, y1), color in found:
        c = [float(v) for v in color[color.index("(") + 1:-1].split(",")] if color.startswith("rgb") else [255, 255, 255]
        a = c[3] if len(c) > 3 else 1
        px = sorted(im.crop((round(WX + x0), round(WY + y0), round(WX + x1), round(WY + y1))).getdata(), key=lum)
        if not px or not a:
            continue
        for behind in (px[len(px) // 100], px[-1 - len(px) // 100]):
            p, q = sorted((lum(behind), lum([a * c[i] + (1 - a) * behind[i] for i in range(3)])))
            worst = min(worst, [round((q + 0.05) / (p + 0.05), 2), text, behind], key=lambda w: w[0])
    return worst


def unreachable():
    """Buttons that lie outside the window, below something else or below the window's own three. (The tab row's own arrow may cover its last tab.)"""
    return page.ask("""const hit = (e, r) => { const t = document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2); return t && (e.contains(t) || t.closest('tp-yt-paper-tabs')?.contains(e) ||  t.contains(e) && t.closest('button, a, yt-icon-button, tp-yt-paper-item, .search-box') ); };
        const all = ['#guide-button', '.search-button', '.right-content > *', '#guide-wrapper tp-yt-paper-item', '#mini-guide tp-yt-paper-item', '.play-pause-button, #play-pause-button',
          '.next-button', '.previous-button', '.toggle-player-page-button, .ytmusicMiniPlayerTogglePlayerPageButton', 'tp-yt-paper-tab'];
        const bad = [];
        for (const s of all) for (const e of document.querySelectorAll(`ytmusic-app-layout :is(${s})`)) {
          const r = e.getBoundingClientRect(), opened = document.querySelector('ytmusic-app-layout').hasAttribute('player-page-open');
          if (!r.width || !e.checkVisibility({ opacityProperty: true, visibilityProperty: true }) || e.closest('ytmusic-player, [slot="player-page"]') && !opened) continue;
          if (e.closest('ytmusic-player')) continue;
          if (r.left < 0 || r.right > content.innerWidth + 1 || r.bottom > content.innerHeight || r.top < 0 || r.left < 80 && r.top < 40 || !hit(e, r)) bad.push([s, e.className, Math.round(r.x), Math.round(r.y), Math.round(r.right)]);
        }
        return bad;""")


def reachable(name, alone=()):
    """alone: what the theme itself has put out of reach."""
    lost = [b[0] for b in alone]
    bad = [b for b in unreachable() if b[0] not in lost]
    ui.check(f"{name}: every button can be reached", not bad, bad or (f"the theme alone hides {sorted(set(lost))}" if lost else ""))


def under_theme(name, full):
    """The theme alone and with us."""
    look("off")
    alone, hidden = page.ask(PAINT), unreachable()
    ui.capture(f"{name}-alone")
    look("")
    ours = page.ask(PAINT)
    ui.capture(name)
    diff = [(v["is"], {p: (v[p][:60], ours[k][p][:60]) for p in v if p != 'is' and p in ours[k] and v[p] != ours[k][p]}) for k, v in alone.items() if k in ours]
    diff = [d for d in diff if d[1]]
    ui.check(f"{name}: everything has the theme's paint", noticed() and len(ours) > 60 and not diff, (len(diff), diff[:4]))
    if not full:
        reachable(name, hidden)


def shelfs_look(name, full):
    """Without such a theme the look is complete, and as before."""
    got = page.ask("""const g = (s, p) => { const e = document.querySelector(s); return e ? getComputedStyle(e)[p] : ''; };
        return [g('#guide-wrapper .shelf-item .shelf-icon', 'color'), g('body', 'fontFamily'), getComputedStyle(document.body).getPropertyValue('--ytmusic-background').trim() != '#030303']""")
    ui.check(f"{name}: Shelf's look is complete", not noticed() and (full or got[0] in ("rgb(250, 45, 72)", "rgb(243, 30, 54)")) and got[2], got)
    if not full:
        reachable(name)
    new = Image.open(ui.capture(name)).convert("RGB")
    if BEFORE:
        width = page.ask("return content.innerWidth")
        box = (0, 0, 1440, 900) if full else (WX + 1, WY + 1, WX + width - 1, WY + 769)   # not the window's outermost pixels: KWin's
        for _ in range(4):   # a picture may still be loading
            user_sheet(BEFORE)
            old = Image.open(ui.capture(f"{name}-before")).convert("RGB")
            moved = ImageChops.difference(new.crop(box), old.crop(box)).getbbox()
            user_sheet(MINE)
            if not moved:
                break
            new = Image.open(ui.capture(name)).convert("RGB")
        ui.check(f"{name}: the same pixels as before", not moved, moved)


MINE = f"{HERE}/../../session/music/userContent.css"
if BEFORE:   # both are put in by user_sheet(), so that they stand in the same place
    open(TEST + "/files/userContent.css", "w").close()
time.sleep(6)
ui.hold_pointer()
cli()
ui.check("the window is there", wait(lambda: len(windows()) == 1, 90), windows())
main_window(WX, WY, 1300, 770)
page = Probe(PROFILE)


def there():
    try:
        return page.ask("return !!document.querySelector('video')")
    except (RuntimeError, TimeoutError):   # the window is there before the page
        return False


wait(there, 90)
if BEFORE:
    user_sheet(MINE)
adverts_over()
time.sleep(4)
wait(lambda: page.ask("return (document.getElementById('blyrics-custom-style')?.textContent.length || 0) > 20"), 30)
time.sleep(1)
ui.check(f"{NAME}: {'a' if WHOLE else 'not a'} theme for the whole page", noticed() == WHOLE)
print("info YouTube gave the", "new" if page.ask("return !!document.querySelector('ytmusic-miniplayer')") else "old", "player bar", flush=True)
for width in WIDTHS:
    main_window(WX, WY, width, 770)
    for what in PAGES if width == WIDTHS[0] else [p for p in PAGES if p in ("home", "album", "queue", "lyrics")]:
        name = f"{MODE}-{NAME}-{width}-{what}"
        ok = show(what)
        still()
        ui.check(f"{name}: shown", ok)
        if WHOLE:
            under_theme(name, what == "full")
        elif not THEME or BEFORE:
            shelfs_look(name, what == "full")
        else:
            ui.capture(name)
        if what == "full":
            ui.key(ui.ESC, 2)
            main_window(WX, WY, width, 770)

BAR = "[slot=\"player-bar\"]"
player(False)
main_window(WX, WY, WIDTHS[0], 770)
go(BROWSE["home"])
still()
print("info readable: the capsule", contrast(BAR, f"{MODE}-{NAME}-behind"), "sidebar", contrast("#guide-wrapper", f"{MODE}-{NAME}-behind"), flush=True)
if WHOLE:
    style("#content.ytmusic-app-layout::after { content: ''; position: fixed; inset: 0; background: #fff; }", "t-white")
    worst = contrast(BAR, f"{MODE}-{NAME}-behind")
    ui.capture(f"{MODE}-{NAME}-white-page")
    style("", "t-white")
    ui.check("the capsule's letters are readable over a white page (4.5)", worst[0] >= 4.5, worst)
    if page.place(".shelf-lyrics"):
        tap(page.place(".shelf-lyrics"), 2)
        at = page.ask("""const b = document.querySelector('[slot="player-bar"]').getBoundingClientRect(), s = getComputedStyle(document.querySelector('ytmusic-app'), '::after');
            return [document.documentElement.getAttribute('shelf-pane'), Math.round(b.x), Math.round(b.width), Math.round(parseFloat(s.left)), Math.round(parseFloat(s.width))]""")
        ui.capture(f"{MODE}-{NAME}-pane")
        ui.check("the pane under the theme: the capsule's dark ground moves with it", at[0] == "lyrics" and at[1:3] == at[3:5], at)
        tap(page.place(".shelf-lyrics"), 2)
    look("on")
    ui.check("--music-page-look: on keeps Shelf's paint under any theme", page.ask("return getComputedStyle(document.body).getPropertyValue('--m-bar-ground')") != "")
    look("")
    cli("--lyrics")
    wait(lambda: len(windows()) == 2, 15)
    time.sleep(2)
    page.ask("""const c = content.wrappedJSObject.browser || content.wrappedJSObject.chrome, own = o => Components.utils.cloneInto(o, content);
        await c.storage.sync.remove('customCSS');
        await c.storage.local.set(own({ customCSS: %s, cssCompressed: false })); await c.storage.sync.set(own({ cssStorageType: 'local', cssCompressed: false }));"""
             % json.dumps(open(SHELFS, encoding="utf-8").read()), "options/index.html")
    ui.check("back to Shelf's lyrics theme while Music runs: the look is complete again", wait(lambda: not noticed(), 10))
    time.sleep(1)
    print("info", page.ask("return getComputedStyle(document.querySelector('#guide-wrapper .shelf-item .shelf-icon')).color"), flush=True)
cli("--quit")
wait(lambda: not windows(), 15)
ui.finish()
