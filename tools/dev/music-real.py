#!/usr/bin/env python3
"""Runs inside tools/dev/music-real.sh."""
import glob
import json
import os
import re
import sqlite3
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from music_probe import Probe  # noqa: E402

MODE, TEST = sys.argv[1], os.environ["MUSIC_TEST"]
PROFILE = TEST + "/shelf-music"
RUN = os.environ["XDG_RUNTIME_DIR"]
APP = "app.zen_browser.zen.org.shelf.music"
KEYS = {"playpause": 164, "next": 163}
T = json.load(open(f"{ui.HERE}/../../design/tokens.json"))["metrics"]["widgets"]
X, Y = T["margin"], 28 + T["top"]
MY = Y + T["small"] + T["gap"]
PLAY = X + T["padding"] * 2 + T["nowPlayingArtMedium"] + T["nowPlayingGlyph"] / 2 + T["nowPlayingButton"] + T["weatherHourGap"], \
    MY + T["small"] - T["padding"] - T["nowPlayingButton"] / 2


def wait(cond, secs):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.4)
    return False


def players():
    out = subprocess.run(["busctl", "--user", "list", "--no-legend"], capture_output=True, text=True).stdout
    return [line.split()[0] for line in out.splitlines() if line.startswith("org.mpris.MediaPlayer2.")]


def prop(name):
    if not players():
        return None
    out = subprocess.run(["busctl", "--user", "--json=short", "get-property", players()[0], "/org/mpris/MediaPlayer2",
                          "org.mpris.MediaPlayer2.Player", name], capture_output=True, text=True).stdout
    return json.loads(out)["data"] if out else None


def song():
    m = prop("Metadata") or {}
    return m.get("xesam:title", {}).get("data"), m.get("mpris:artUrl", {}).get("data", "")


def windows():
    out = ui.kwin_js('for (const w of workspace.windowList()) if (w.normalWindow && String(w.resourceClass).includes("zen")) '
                     'print(w.resourceClass + "|" + w.caption + "|" + w.minimized)')
    return [line for line in out.splitlines() if "|" in line]


def cli(*args):
    return subprocess.run(["shelf-music", *args], capture_output=True, text=True, timeout=60)


def main_window(x, y, w, h):
    ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music") && w.caption == "Music") '
               f'w.frameGeometry = {{ x: {x}, y: {y}, width: {w}, height: {h} }}')
    time.sleep(1)


def tap(place, settle=0.6):
    """A click on a place Probe gives, which counts from the window's corner."""
    x, y = map(float, ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music") && w.caption == "Music") '
                                 'print(w.frameGeometry.x + " " + w.frameGeometry.y)').split())
    ui.click(x + place[0], y + place[1], settle)


def adverts_over(secs=180):
    end = time.time() + secs
    while time.time() < end:
        if not page.ask("return !!document.querySelector('.ad-showing')"):
            return True
        skip = page.place(".ytp-skip-ad-button, .ytp-ad-skip-button-modern, .ytp-ad-skip-button")
        if skip:
            tap(skip)
        time.sleep(1)
    return False


def lyrics():
    return page.ask("""const all = [...document.querySelectorAll('.blyrics--line')], now = all.findIndex(l => l.classList.contains('blyrics--active'));
        const rects = all.map(l => l.getBoundingClientRect());
        return { sync: document.querySelector('.blyrics-container')?.dataset.sync || '', lines: all.length, now,
                 shown: rects.filter(r => r.width && r.bottom > 0 && r.top < window.innerHeight).length,
                 time: document.querySelector('video').currentTime,
                 blur: all.map(l => getComputedStyle(l).filter), at: all.map(l => +l.dataset.time),
                 font: all[now] ? getComputedStyle(all[now]).fontFamily : '',
                 scrolling: !!document.querySelector('.blyrics-user-scrolling') }""")


time.sleep(6)
ui.hold_pointer()
t0 = time.time()
r = cli()
ui.check("shelf-music starts", r.returncode == 0, r.stderr[-300:])
ui.check("one window, called Music", wait(lambda: windows() == [f"{APP}|Music|false"], 40), windows())
print(f"info window after {time.time() - t0:.1f} s", flush=True)
ui.check("Better Lyrics came from addons.mozilla.org", os.path.exists(PROFILE + "/extensions/betterlyrics@boidu.dev.xpi"), r.stderr[-300:])
ui.check("the song is announced as a player", wait(lambda: len(players()) == 1, 60), players())
main_window(200, 110, 1228, 758)
page = Probe(PROFILE)
ui.check(f"the page knows that the desktop is {MODE}", page.ask("return matchMedia('(prefers-color-scheme: dark)').matches") == (MODE == "dark"))
ui.check("the adverts end", adverts_over())
wait(lambda: song()[1], 20)
time.sleep(4)
print("info", song(), prop("PlaybackStatus"), flush=True)
art = song()[1]
ui.check("the artwork is in Music's own folder and readable", art.startswith(f"file://{PROFILE}/data/firefox-mpris/") and os.path.getsize(art[7:]) > 500, art)
ui.capture(f"{MODE}-real-1-player")

tab = page.place("tp-yt-paper-tab", "Lyrics")
ui.check("there is a Lyrics tab", tab)
tap(tab)
wait(lambda: lyrics()["lines"] and lyrics()["sync"] != "none", 60)     # unsynced lines come first, from YouTube
ly = lyrics()
ui.check("lyrics lines appear", ly["lines"] > 10 and ly["shown"] >= 3, (ly["lines"], ly["shown"]))
ui.check("they are timed word by word", ly["sync"] == "richsync", ly["sync"])
ui.check("a line is being sung", wait(lambda: lyrics()["now"] >= 0, 40))
ui.move(700, 880)
time.sleep(1)
ui.capture(f"{MODE}-real-2-lyrics")
ly = lyrics()
ui.check("the sung line is sharp and in SF Pro, others are blurred", ly["now"] >= 0 and "SF Pro" in ly["font"] and ly["blur"][ly["now"]] == "none"
         and "blur" in ly["blur"][ly["now"] + 3], (ly["now"], ly["font"]))
want = ly["now"] + 2
tap(page.ask("""const r = document.querySelectorAll('.blyrics--line')[%d].getBoundingClientRect(); return [r.x + 40, r.y + r.height / 2]""" % want), 1.5)
ly2 = lyrics()
ui.check("a click on a line goes there", 0 <= ly2["time"] - ly["at"][want] < 4, (ly["at"][want], ly2["time"]))
x, y = page.ask("const r = document.querySelector('#tab-renderer').getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2]")
ui.move(200 + x, 110 + y)
ui.pointer("wheel", 15, 6, 30)
time.sleep(0.6)
ly = lyrics()
ui.check("scrolled by hand: all lines are sharp", ly["scrolling"] and set(ly["blur"]) == {"none"}, set(ly["blur"]))
resume = page.place(".autoscroll-resume-button")
if resume:
    tap(resume, 1)
ui.check("and back to the sung line", wait(lambda: not lyrics()["scrolling"], 40))

db = sqlite3.connect(f"file:{PROFILE}/storage-sync-v2.sqlite?mode=ro", uri=True)
data = json.loads(db.execute("select data from storage_sync_data where ext_id='betterlyrics@boidu.dev'").fetchone()[0])
db.close()
mine = open(TEST + "/files/lyrics-theme.css", encoding="utf-8").read()
ui.check("Better Lyrics still has Shelf's theme", data.get("customCSS") == mine, sorted(data)[:12])

ui.key(KEYS["playpause"], 2)
ui.check("the media key pauses", prop("PlaybackStatus") == "Paused", prop("PlaybackStatus"))
main_window(420, 110, 1000, 700)
ui.click(*PLAY, 2)
ui.check("play in the widget", prop("PlaybackStatus") == "Playing", prop("PlaybackStatus"))
before = song()
ui.key(KEYS["next"], 3)
changed = wait(lambda: song()[0] != before[0] and song()[1], 30)
ui.check("next: another song", changed, (before, song()))
time.sleep(2)
adverts_over()
time.sleep(1)
ui.capture(f"{MODE}-real-3-next")
BAR = """const t = document.querySelector('ytmusic-player-bar .title, .ytmusicTrackInfoTitle'), r = t.getBoundingClientRect();
    const b = t.closest('ytmusic-player-bar, ytmusic-miniplayer').getBoundingClientRect();
    return { room: r.width, wants: t.scrollWidth, x: b.x, y: b.y, w: b.width, h: b.height, width: window.innerWidth }"""
for width in (1400, 1000, 720):
    main_window(20, 110, width, 700)
    bar = page.ask(BAR)
    ui.check(f"{width} px: the song's name has room in the player bar", bar["width"] == width and bar["room"] >= min(bar["wants"], 160), bar)
    ui.capture(f"{MODE}-real-3-bar-{width}")
main_window(420, 110, 1000, 700)
line, was = page.ask("""const r = document.querySelector('ytmusic-player-bar > #progress-bar, .ytMusicMiniPlayerProgressBarWrapper').getBoundingClientRect();
    return [r.x + r.width / 2, r.y + r.height / 2]"""), lyrics()["time"]
length = page.ask("return document.querySelector('video').duration")
tap(line, 1.5)
ui.check("a click on the middle of the time line goes to the middle", abs(lyrics()["time"] - length / 2) < length * 0.05, (was, lyrics()["time"], length))
ui.shell("ToggleControlCenter")
time.sleep(1.2)
ui.capture(f"{MODE}-real-4-cc")
ui.shell("CloseAll")

ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music")) w.minimized = true')
time.sleep(1.5)
ui.check("put away: the music goes on", prop("PlaybackStatus") == "Playing", prop("PlaybackStatus"))
ui.click(X + 40, Y + 40, 3)
ui.check("a click on the artwork brings it back", windows() == [f"{APP}|Music|false"] and ui.active_window().split("|")[0] == APP, windows())
r = cli("--lyrics")
ui.check("the lyrics settings open", r.returncode == 0 and wait(lambda: len(windows()) == 2, 15), windows())
time.sleep(3)
ui.capture(f"{MODE}-real-5-settings")
card = page.ask("const r = document.querySelector('.page.active > *').getBoundingClientRect(); return [r.left, window.innerWidth - r.right]", "options/index.html")
ui.check("their content fills the window", max(card) <= 40 and abs(card[0] - card[1]) < 2, card)
r = cli("--quit")
ui.check("quit", r.returncode == 0 and wait(lambda: not windows() and not players(), 15), (windows(), players()))
time.sleep(1.5)
ui.capture(f"{MODE}-real-6-quit")
ui.click(X + 40, Y + 40, 1)
ui.check("nothing plays: a click on the widget opens Music", wait(lambda: len(windows()) == 1, 40), windows())
db = sqlite3.connect(f"file:{PROFILE}/storage-sync-v2.sqlite?mode=ro", uri=True)
again = json.loads(db.execute("select data from storage_sync_data where ext_id='betterlyrics@boidu.dev'").fetchone()[0])
db.close()
ui.check("the theme is still there after a restart", again.get("customCSS") == mine)
cli("--quit")
wait(lambda: not windows(), 15)
log = open(PROFILE + "/zen.log", errors="replace").read()
print("info zen says:", sorted(set(re.findall(r"shelf-music:.{0,160}", log)))[:5], flush=True)
ids = [d for d in os.listdir(RUN + "/.flatpak") if d.isdigit()] if os.path.isdir(RUN + "/.flatpak") else []
for i in ids:   # this session's sandboxes only: its own XDG_RUNTIME_DIR lists them
    subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
ui.finish()
