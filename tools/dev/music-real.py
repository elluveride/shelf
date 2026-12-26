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


time.sleep(6)
ui.hold_pointer()
t0 = time.time()
r = cli()
ui.check("shelf-music starts", r.returncode == 0, r.stderr[-300:])
ui.check("one window, called Music", wait(lambda: windows() == [f"{APP}|Music|false"], 40), windows())
print(f"info window after {time.time() - t0:.1f} s", flush=True)
ui.check("Better Lyrics came from addons.mozilla.org", os.path.exists(PROFILE + "/extensions/betterlyrics@boidu.dev.xpi"), r.stderr[-300:])
ui.check("the song is announced as a player", wait(lambda: len(players()) == 1, 60), players())
ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music")) w.frameGeometry = { x: 200, y: 110, width: 1228, height: 758 }')
wait(lambda: song()[1], 20)
time.sleep(4)
print("info", song(), prop("PlaybackStatus"), flush=True)
art = song()[1]
ui.check("the artwork is in Music's own folder and readable", art.startswith(f"file://{PROFILE}/data/firefox-mpris/") and os.path.getsize(art[7:]) > 500, art)
ui.capture(f"{MODE}-real-1-player")
ui.click(200 + 855, 110 + 108, 12)     # the Lyrics tab
ui.capture(f"{MODE}-real-2-lyrics")

db = sqlite3.connect(f"file:{PROFILE}/storage-sync-v2.sqlite?mode=ro", uri=True)
data = json.loads(db.execute("select data from storage_sync_data where ext_id='betterlyrics@boidu.dev'").fetchone()[0])
db.close()
mine = open(TEST + "/files/lyrics-theme.css", encoding="utf-8").read()
ui.check("Better Lyrics still has Shelf's theme", data.get("customCSS") == mine, sorted(data)[:12])

ui.key(KEYS["playpause"], 2)
ui.check("the media key pauses", prop("PlaybackStatus") == "Paused", prop("PlaybackStatus"))
ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music")) w.frameGeometry = { x: 420, y: 110, width: 1000, height: 700 }')
time.sleep(1)
ui.click(*PLAY, 2)
ui.check("play in the widget", prop("PlaybackStatus") == "Playing", prop("PlaybackStatus"))
before = song()
ui.key(KEYS["next"], 3)
changed = wait(lambda: song()[0] != before[0] and song()[1], 30)
ui.check("next: another song", changed, (before, song()))
time.sleep(2)
ui.capture(f"{MODE}-real-3-next")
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
