#!/usr/bin/env python3
"""Runs inside tools/dev/music-real.sh with MUSIC_SCRIPT=music-theme.py. With MUSIC_THEME=<a Better Lyrics theme that styles the whole
page, like "Dynamic Background" from its store>: is what the theme draws behind the page also seen behind the sidebar? Without: does
the sidebar have Shelf's colour? Home and player page, wide and folded."""
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

THEME = os.environ.get("MUSIC_THEME")
sys.argv = [sys.argv[0], sys.argv[1]]
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "music-real.py"), encoding="utf-8").read()
exec(compile(src[:src.index("\ntime.sleep(6)\n")], "music-real.py", "exec"))   # its helpers only

# every element under a point of the sidebar that paints something there, front to back
UNDER = """const seen = e => { for (; e; e = e.parentElement) if (+getComputedStyle(e).opacity < 0.05) return false; return true; };
return [%s].map(([x, y]) => document.elementsFromPoint(x, y).concat([document.documentElement]).flatMap(e =>
    ['', '::before', '::after'].map(p => [e, p, getComputedStyle(e, p || null)])).filter(([e, p, s]) =>
      (!p || s.content !== 'none') && seen(e) && (s.backgroundColor !== 'rgba(0, 0, 0, 0)' || s.backgroundImage !== 'none')).map(([e, p, s]) =>
      e.tagName.toLowerCase() + (e.id ? '#' + e.id : '') + p + ' ' + s.backgroundColor + (s.backgroundImage !== 'none' ? ' +image' : '') +
      (s.backdropFilter !== 'none' ? ' ' + s.backdropFilter : '')))"""


def solid(row):
    c = row.split("rgb", 1)[1].split(")")[0].split("(")[1].split(",") if "rgb" in row else []
    return len(c) == 3 or (len(c) == 4 and float(c[3]) > 0.9)


def look(name, points="[100, 300], [40, 640]"):
    time.sleep(2)
    shot = ui.capture(f"{MODE}-{'theme' if THEME else 'plain'}-{name}")
    under = page.ask(UNDER % points)
    print("info", name, json.dumps(under), flush=True)
    if THEME:
        side = [r for rows in under for r in rows if ("guide" in r) and solid(r)]
        ui.check(f"{name}: nothing solid in the sidebar", not side, side)
    elif "player" not in name:   # without such a theme the sidebar has its own colour, from the top edge down
        want = (42, 41, 41) if MODE == "dark" else (236, 235, 235)
        im = Image.open(shot).convert("RGB")
        got = [im.getpixel((100 + 6, 60 + y)) for y in (60, 330, 640)]
        ui.check(f"{name}: the sidebar's colour", all(max(abs(a - b) for a, b in zip(g, want)) <= 3 for g in got), got)


time.sleep(6)
ui.hold_pointer()
cli()
ui.check("the window is there", wait(lambda: len(windows()) == 1, 40), windows())
main_window(100, 60, 1300, 800)
page = Probe(PROFILE)
wait(lambda: page.ask("return !!document.querySelector('video')"), 40)
adverts_over()
time.sleep(4)
look("1-player")
OPEN = "return document.querySelector('ytmusic-app-layout').hasAttribute('player-page-open')"
for _ in range(4):   # an advert that has just begun swallows the click
    close = page.place(".toggle-player-page-button, .ytmusicMiniPlayerTogglePlayerPageButton")
    if not page.ask(OPEN):
        break
    if close:
        tap(close, 2.5)
ui.check("the player page closes", not page.ask(OPEN))
look("2-browse")
x, y = 700, 400
ui.move(100 + x, 60 + y)
ui.pointer("wheel", 15, 8, 30)
look("2b-browse-scrolled")
main_window(100, 60, 860, 700)
look("3-browse-folded", "[40, 300]")
main_window(100, 60, 1300, 800)
cli("--quit")
wait(lambda: not windows(), 15)
ui.finish()
