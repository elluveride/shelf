#!/usr/bin/env python3
"""Runs inside tools/dev/music-zen.sh."""
import array
import functools
import http.server
import json
import math
import os
import subprocess
import sys
import threading
import time
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE, URL, TEST = sys.argv[1], os.environ["MUSIC_URL"], os.environ["ZEN_TEST"]
RUN = os.environ["XDG_RUNTIME_DIR"]
PAGE = RUN + "/page"
COLOURS = {"Music": [(200, 40, 60), (40, 120, 200), (40, 170, 80)], "Web": [(230, 200, 40), (160, 60, 200), (240, 130, 30)]}
APP = "app.zen_browser.zen.org.shelf.music"   # KWin: a Flatpak only gets window ids below its own
KEYS = {"playpause": 164, "next": 163, "previous": 165, "stop": 166}
T = json.load(open(f"{ui.HERE}/../../design/tokens.json"))["metrics"]["widgets"]
X, Y = T["margin"], 28 + T["top"]                       # the small widget; the medium one is below it
MY = Y + T["small"] + T["gap"]
BTN = T["nowPlayingButton"]
MB = X + T["padding"] * 2 + T["nowPlayingArtMedium"] + T["nowPlayingGlyph"] / 2, MY + T["small"] - T["padding"] - BTN / 2
STEP = BTN + T["weatherHourGap"]
asked, procs = [], []


class Page(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith("/log?"):
            asked.append(self.path[5:])
            self.send_response(204)
            self.end_headers()
        else:
            super().do_GET()

    def log_message(self, *a):
        pass


def zen(app_id, profile, url):
    """As shelf-music does it. The real home is where Flatpak keeps the app's data; only the throwaway profile is used."""
    home = os.environ["SHELF_REAL_HOME"]
    env = dict(os.environ, HOME=home, XDG_DATA_HOME=home + "/.local/share")
    with open(f"{TEST}/{profile}/user.js", "a") as f:   # an address on the command line would open in a "Little Zen" window
        f.write(f'user_pref("browser.startup.homepage", "{url}");\nuser_pref("browser.startup.page", 1);\n')
    log = open(f"{RUN}/zen-{profile}.log", "w")
    p = subprocess.Popen(["flatpak", "run", "--command=/usr/bin/bash", "app.zen_browser.zen", "-c",
                          'export MOZ_DESKTOP_FILE_NAME="$0" TMPDIR=$XDG_CACHE_HOME/tmp XDG_DATA_HOME="$1/data"; exec /app/zen/zen --name "$0" --profile "$1" --no-remote',
                          app_id, f"{TEST}/{profile}"], env=env, stdout=log, stderr=log, start_new_session=True)
    procs.append(p)
    return p


def names():
    out = subprocess.run(["busctl", "--user", "list", "--no-legend"], capture_output=True, text=True).stdout
    return [line.split()[0] for line in out.splitlines() if line.startswith("org.mpris.MediaPlayer2.")]


def wait(what, cond, secs=40):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.3)
    print("info timed out:", what, flush=True)
    return False


def pixel(name):
    """The middle of the medium widget's artwork."""
    im = Image.open(ui.capture(f"{MODE}-zen-{name}")).convert("RGB")
    return im.getpixel((int(X + T["padding"] + 66), int(MY + T["padding"] + 66)))


def like(a, b):   # dimmed widgets are painted at 60 %
    k = sum(b)
    s = sum(a) or 1
    return all(abs(x / s - y / k) < 0.22 for x, y in zip(a, b))


def did(what, act, want):
    n = len(asked)
    act()
    wait(what, lambda: len(asked) > n, 4)
    time.sleep(0.6)
    ui.check(what, asked[n:] == want, asked[n:])


def front():
    return ui.active_window().split("|")[0]


def aside():
    """Out of the widgets' way."""
    ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass.endsWith("org.shelf.music") || w.resourceClass.includes("zen")) '
               '{ w.setMaximize(false, false); w.frameGeometry = { x: 640, y: 240, width: 780, height: 560 } }')
    time.sleep(1.2)


def calculator():
    ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass === "org.shelf.calculator") workspace.activeWindow = w')
    time.sleep(0.6)


time.sleep(6)
ui.hold_pointer()
subprocess.Popen([f"{ui.BUILD}/bin/shelf-calculator"], start_new_session=True)
if URL:
    zen(APP, "shelf-music", URL)
    ui.check("the page is announced as a player", wait("mpris", lambda: len(names()) == 1, 70), names())
    time.sleep(6)
    aside()
    ui.capture(f"{MODE}-youtube-1-widgets")
    calculator()
    ui.shell("ToggleControlCenter")
    time.sleep(1)
    cx = json.loads(ui.kwin_js("print(JSON.stringify(workspace.activeScreen.geometry.width))")) - 14.5 - 292
    ui.click(cx + 252, 43 + 40, 1.6)
    ui.capture(f"{MODE}-youtube-2-cc")
    ui.shell("CloseAll")
    for m in ("Get",):
        print("info", subprocess.run(["busctl", "--user", "--json=short", "call", names()[0], "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties",
                                      "GetAll", "s", "org.mpris.MediaPlayer2.Player"], capture_output=True, text=True).stdout.strip())
    status = lambda: subprocess.run(["busctl", "--user", "get-property", names()[0], "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player",  # noqa: E731
                                     "PlaybackStatus"], capture_output=True, text=True).stdout
    before = status()
    ui.key(KEYS["playpause"], 2)
    ui.check("the play/pause key reaches YouTube Music", status() != before, (before, status()))
    ui.key(KEYS["playpause"], 2)
    ui.key(KEYS["next"], 9)
    ui.capture(f"{MODE}-youtube-3-next")
    print("info", subprocess.run(["busctl", "--user", "--json=short", "call", names()[0], "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties",
                                  "GetAll", "s", "org.mpris.MediaPlayer2.Player"], capture_output=True, text=True).stdout.strip())
else:
    os.makedirs(PAGE)
    with open(f"{ui.HERE}/music-page/index.html", "rb") as src, open(PAGE + "/index.html", "wb") as dst:
        dst.write(src.read())
    with wave.open(PAGE + "/tone.wav", "wb") as w:
        w.setparams((1, 2, 8000, 0, "NONE", ""))
        w.writeframes(array.array("h", [int(3000 * math.sin(i * .35)) for i in range(8000 * 200)]).tobytes())
    for who, colours in COLOURS.items():
        for i, c in enumerate(colours):
            Image.new("RGB", (512, 512), c).save(f"{PAGE}/{who}{i}.png")
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Page, directory=PAGE))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{server.server_address[1]}/index.html#"
    zen(APP, "shelf-music", base + "Music")
    ui.check("Music's player appears", wait("mpris", lambda: len(names()) == 1, 60), names())
    time.sleep(2)
    aside()
    p = pixel("1-music")
    ui.check("its artwork is shown", like(p, COLOURS["Music"][0]), p)
    zen("app.zen_browser.zen", "browser", base + "Web")
    ui.check("the browser's player has another name", wait("mpris", lambda: len(names()) == 2, 60), names())
    wait("web pauses", lambda: "Web-pause" in asked, 30)
    time.sleep(2)
    aside()
    p = pixel("2-browser-paused")
    ui.check("the browser tab is paused again: Music is shown", like(p, COLOURS["Music"][0]), p)
    calculator()
    did("next in the widget", lambda: ui.click(MB[0] + 2 * STEP, MB[1]), ["Music-song1"])
    p = pixel("3-next")
    ui.check("the artwork changes with the song", like(p, COLOURS["Music"][1]), p)
    did("the media key next", lambda: ui.key(KEYS["next"]), ["Music-song2"])
    p = pixel("4-next")
    ui.check("... and again", like(p, COLOURS["Music"][2]), p)
    did("the media key previous", lambda: ui.key(KEYS["previous"]), ["Music-song1"])
    did("the media key play/pause", lambda: ui.key(KEYS["playpause"]), ["Music-pause"])
    did("play in the widget", lambda: ui.click(MB[0] + STEP, MB[1]), ["Music-play"])
    calculator()
    ui.click(X + 40, Y + 40, 1.5)
    ui.check("a click on the artwork brings Music's window forward", front() == APP and not os.path.exists(RUN + "/music-calls"), front())
    # with Music's window in front: the browser itself must not take the key a second time
    did("a media key with Music in front counts once", lambda: ui.key(KEYS["next"]), ["Music-song2"])
    did("stop pauses, and the player stays", lambda: ui.key(KEYS["stop"]), ["Music-pause"])
    did("... so that it can go on", lambda: ui.key(KEYS["playpause"]), ["Music-play"])
    ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass.endsWith("org.shelf.music")) w.closeWindow()')
    print("info windows", ui.kwin_js("for (const w of workspace.windowList()) print(w.resourceClass + '|' + w.caption)").splitlines())
    ui.check("Music closed: its player goes", wait("gone", lambda: len(names()) == 1, 15), names())
    time.sleep(1.5)
    pixel("5-music-closed")
    calculator()
    ui.click(X + 40, Y + 40, 2)      # the browser's player is shown now: its window, not Music
    ui.check("a click on the browser's song opens the browser", front() == "app.zen_browser.zen" and not os.path.exists(RUN + "/music-calls"), front())
for p in procs:
    p.terminate()
ids = [d for d in os.listdir(RUN + "/.flatpak") if d.isdigit()] if os.path.isdir(RUN + "/.flatpak") else []
for i in ids:   # this session's sandboxes only: its own XDG_RUNTIME_DIR lists them
    subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
time.sleep(1)
ui.quit_apps("shelf-calculator", "shelf-keycatcher")
ui.finish()
