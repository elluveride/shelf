#!/usr/bin/env python3
"""Every music control of the shell with real clicks and keys in the nested KWin: Now Playing widget (small, medium), Control
Center (tile, opened up, seeking), media keys, menu bar and Dock menu of Music, opening its window; beside a second player that
is an ordinary Zen. Players are shell/tests/fake-mpris.py, the app is a stand-in (music-wrap.sh).
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_WIDGETS="$(python3 tools/dev/music-shell.py --widgets)" SHELL_WRAP="bash tools/dev/music-wrap.sh $PWD/build" SHOT_SHELLCONF="$(python3 tools/dev/music-shell.py --conf)" \\
  SHOT_APP_CMD='python3 tools/dev/music-shell.py dark' SHOT_APP_WAIT=240 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-music
Reads OUT/run-*.log. The same with real Zen: music-zen.sh."""
import json
import os
import subprocess
import sys
import time

WIDGETS = [{"kind": "nowplaying", "size": "small", "place": "desktop", "col": 0, "row": 0},
           {"kind": "nowplaying", "size": "medium", "place": "desktop", "col": 0, "row": 1},
           {"kind": "nowplaying", "size": "medium", "place": "nc", "order": 0}]
if "--widgets" in sys.argv:
    print(json.dumps({"version": 1, "widgets": WIDGETS}))
    sys.exit()
if "--conf" in sys.argv:
    print("[Dock]\\npins=org.shelf.finder, org.shelf.music, org.shelf.calculator")
    sys.exit()

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
RUN = os.environ["XDG_RUNTIME_DIR"]
CALLS = RUN + "/music-calls"
W, H = json.loads(ui.kwin_js("const g = workspace.activeScreen.geometry; print(JSON.stringify([g.width, g.height]))"))
APP = "app.zen_browser.zen.org.shelf.music"
KEYS = {"playpause": 164, "next": 163, "previous": 165, "stop": 166}
CC_X, CC_Y = W - 14.5 - 4 * 64 - 3 * 12, 28 + 15
NP = (CC_X + 2 * 76, CC_Y)
players = {}


def art(name, colours):
    path = f"{RUN}/{name}.png"
    im = Image.new("RGB", (512, 512), colours[0])
    d = ImageDraw.Draw(im)
    for i in range(8):
        d.ellipse((40 + i * 26, 40 + i * 26, 472 - i * 26, 472 - i * 26), fill=colours[i % len(colours)])
    im.save(path)
    return path


def player(name, bus, profile, *args):
    log = open(f"{RUN}/{name}.calls", "w+")
    p = subprocess.Popen(["python3", f"{ui.HERE}/../../shell/tests/fake-mpris.py", "--name", bus, "--identity", "Mozilla zen", "--desktop", "zen",
                          "--zen-trackid", "--profile", "/home/x/.var/app/app.zen_browser.zen/" + profile, *args],
                         stdin=subprocess.PIPE, stdout=log, text=True)
    players[name] = p
    time.sleep(1)
    return p


def tell(name, line, settle=0.6):
    players[name].stdin.write(line + "\n")
    players[name].stdin.flush()
    time.sleep(settle)


def calls(name):
    return [x[5:].strip() for x in open(f"{RUN}/{name}.calls") if x.startswith("CALL")]


def app_calls():
    try:
        return open(CALLS).read().splitlines()
    except FileNotFoundError:
        return []


def did(name, what, act, want, *others):
    """`act` makes exactly the calls `want` on player `name`, and none on the others."""
    before = {n: len(calls(n)) for n in (name, *others)}
    act()
    time.sleep(0.5)
    got = calls(name)[before[name]:]
    ui.check(what, [g.split()[0] for g in got] == want and all(len(calls(n)) == before[n] for n in others), got)


def shot(name):
    return ui.capture(f"{MODE}-{name}")


def widget(i):
    """top-left of widget i on the desktop, from the grid (tokens widgets.*)."""
    return ORIGIN[0] + WIDGETS[i]["col"] * PITCH, ORIGIN[1] + WIDGETS[i]["row"] * PITCH


def cc(on):
    shown = bool(ui.kwin_js('for (const w of workspace.windowList()) if (!w.deleted && !w.hidden && w.resourceClass.includes("shelf") && w.layer >= 5 '
                            f'&& w.frameGeometry.y === 28 && w.frameGeometry.width === {W} && w.frameGeometry.height > 600) {{ print("yes"); break }}'))
    if shown != on:
        ui.shell("ToggleControlCenter")
        time.sleep(0.9)


def front():
    return ui.active_window().split("|")[0]


def elsewhere():
    ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass === "org.shelf.calculator") workspace.activeWindow = w')
    time.sleep(0.5)


tokens = json.load(open(f"{ui.HERE}/../../design/tokens.json"))["metrics"]["widgets"]
SMALL, GAP = tokens["small"], tokens["gap"]
PITCH = SMALL + GAP
ORIGIN = tokens["margin"], 28 + tokens["top"]
if __name__ != "__main__":
    raise SystemExit

time.sleep(8)
ui.hold_pointer()
idle = shot("0-nothing-plays")
x, y = widget(0)
ui.click(x + 30, y + 30, 3)
ui.check("nothing plays: a click on the widget opens Music", app_calls()[:1] == ["start "] and front() == APP, (app_calls(), front()))
subprocess.Popen([f"{ui.BUILD}/bin/shelf-calculator"], start_new_session=True)
ui.window("org.shelf.calculator", 20)
time.sleep(1)

red, blue = art("one", ["#c0392b", "#f1c40f", "#2c3e50"]), art("two", ["#2980b9", "#8e44ad", "#ecf0f1"])
player("music", "firefox.instance_1_12", "shelf-music", "--track", "Midnight City|M83|Hurry Up, We're Dreaming", "--track", "Wait|M83|Hurry Up, We're Dreaming",
       "--track", "A Very Long Title That Goes On <b>and On</b> &amp; On, Live at the Hollywood Bowl (2026 Remaster)|The Orchestra of Unreasonably Long Names, Somebody Else|LP",
       "--track", "\u05e9\u05d9\u05e8 \u05d9\u05e9\u05e8\u05d0\u05dc\u05d9 \u05d0\u05e8\u05d5\u05da \u05de\u05d0\u05d5\u05d3 \u05e9\u05dc\u05d0 \u05e0\u05d2\u05de\u05e8 \u05d0\u05e3 \u05e4\u05e2\u05dd|\u05d6\u05de\u05e8|LP",
       "--art", red, "--art", blue, "--art", blue, "--art", "")
time.sleep(1)
shot("1-widgets")

# ---- widgets
mx, my = widget(1)
BTN = tokens["nowPlayingButton"]
did("music", "small widget: play/pause", lambda: ui.click(x + SMALL - tokens["padding"] - BTN / 2, y + tokens["padding"] + BTN / 2), ["PlayPause"])
did("music", "... and again", lambda: ui.click(x + SMALL - tokens["padding"] - BTN / 2, y + tokens["padding"] + BTN / 2), ["PlayPause"])
bx = mx + tokens["padding"] + tokens["nowPlayingArtMedium"] + tokens["padding"] - (BTN - tokens["nowPlayingGlyph"]) / 2 + BTN / 2
by, step = my + SMALL - tokens["padding"] - BTN / 2, BTN + tokens["weatherHourGap"]
did("music", "medium widget: next", lambda: ui.click(bx + 2 * step, by), ["Next"])
shot("2-widgets-next")
did("music", "medium widget: previous", lambda: ui.click(bx, by), ["Previous"])
did("music", "medium widget: play/pause", lambda: ui.click(bx + step, by), ["PlayPause"])
did("music", "medium widget: play again", lambda: ui.click(bx + step, by), ["PlayPause"])
elsewhere()
n = len(app_calls())
ui.click(mx + 60, my + 60, 1.2)
ui.check("a click on the artwork brings Music forward, without a second start", front() == APP and not [c for c in app_calls()[n:] if c.startswith("start")], front())
tell("music", "prop CanGoNext false")
n = len(app_calls())
elsewhere()
did("music", "an advertisement: next is dimmed and does nothing", lambda: ui.click(bx + 2 * step, by), [])
ui.check("... and doesn't open the app either", front() != APP, front())
shot("3-widgets-ad")
tell("music", "prop CanGoNext true")
for i, name in ((2, "4-widgets-long"), (3, "5-widgets-rtl-no-art")):
    tell("music", f"track {i}", 1.6)
    shot(name)
    cc(True)
    shot(name.replace("widgets", "cc"))
    cc(False)
tell("music", "track 0")

# ---- media keys, with an app in front that would take them
ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass.endsWith("org.shelf.music")) workspace.activeWindow = w')
time.sleep(0.5)
n = len(app_calls())
for key, want in (("playpause", "PlayPause"), ("playpause", "PlayPause"), ("next", "Next"), ("previous", "Previous"), ("stop", "Pause")):
    did("music", f"media key {key}", lambda: ui.key(KEYS[key]), [want])
ui.check("the front window gets none of them", not [c for c in app_calls()[n:] if c.startswith("key")], app_calls()[n:])
tell("music", "status Playing")

# ---- Control Center
cc(True)
shot("6-cc")
did("music", "Control Center: next", lambda: ui.click(NP[0] + 108.5, NP[1] + 110.5), ["Next"])
did("music", "Control Center: previous", lambda: ui.click(NP[0] + 32, NP[1] + 110.5), ["Previous"])
did("music", "Control Center: play/pause", lambda: ui.click(NP[0] + 71, NP[1] + 110.5), ["PlayPause"])
did("music", "Control Center: play", lambda: ui.click(NP[0] + 71, NP[1] + 110.5), ["PlayPause"])
elsewhere()
cc(True)
ui.click(NP[0] + 34, NP[1] + 33, 1.2)
ui.check("Control Center: the artwork opens Music", front() == APP, front())
cc(True)
ui.click(NP[0] + 100, NP[1] + 40, 1.5)      # beside the artwork: opened up
shot("7-cc-expanded")
pad, art_h, gap, hit = 14, 72, 12, 18
bar_y = CC_Y + pad + art_h + gap + hit / 2
did("music", "opened up: seeking to the middle", lambda: ui.click(CC_X + 146, bar_y), ["SetPosition"])
to = int(calls("music")[-1].split()[-1]) / 1e6
ui.check("... to the place that was clicked", 95 < to < 105, to)
time.sleep(1.2)
shot("8-cc-sought")
row = bar_y + hit / 2 + 16 + gap + 22
did("music", "opened up: next", lambda: ui.click(CC_X + 146 + 64, row), ["Next"])
did("music", "opened up: play/pause", lambda: ui.click(CC_X + 146, row), ["PlayPause"])
did("music", "opened up: play", lambda: ui.click(CC_X + 146, row), ["PlayPause"])
cc(False)

# ---- the widget in Notification Center
elsewhere()
ui.shell("ToggleNotificationCenter")
time.sleep(1.2)
nc = shot("8b-nc")
im = Image.open(nc).convert("RGB")
# its artwork is the only red thing on the right
ys = [yy for yy in range(60, H - 100, 4) if im.getpixel((W - 17 - 344 + 16 + 6, yy))[0] > im.getpixel((W - 17 - 344 + 16 + 6, yy))[2] + 60]
ui.check("Notification Center shows the widget", bool(ys), ys[:2])
if ys:
    ui.click(W - 17 - 344 + 60, ys[len(ys) // 2], 1.5)
    ui.check("... and a click on it opens Music", front() == APP, front())
ui.shell("CloseAll")

# ---- an ordinary Zen beside it
player("web", "firefox.instance_1_15", ".zen/ab.Default", "--status", "Paused", "--track", "Cat Video|Channel|")
did("music", "a paused browser tab: the keys stay with Music", lambda: ui.key(KEYS["next"]), ["Next"], "web")
tell("web", "status Playing")
did("web", "a video that plays gets the keys", lambda: ui.key(KEYS["next"]), ["Next"], "music")
tell("music", "track 1")
did("web", "... also after Music's next song", lambda: ui.key(KEYS["previous"]), ["Previous"], "music")
shot("9-video-shown")

# ---- Music's menus steer Music
ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass.endsWith("org.shelf.music")) workspace.activeWindow = w')
time.sleep(0.8)
ui.shell("OpenMenuAt", 1)
time.sleep(0.6)
shot("10-menu-music")
for _ in range(2):
    ui.key(ui.DOWN, 0.15)
ui.key(ui.RETURN, 1)
ui.check("Lyrics and Themes... starts shelf-music --lyrics", "start --lyrics" in app_calls(), app_calls()[-2:])
ui.shell("OpenMenuAt", 2)
time.sleep(0.6)
shot("11-menu-controls")
ui.key(ui.DOWN, 0.2)
did("music", "Controls > Pause goes to Music, not to the video", lambda: ui.key(ui.RETURN, 0.8), ["PlayPause"], "web")
ui.shell("DockMenu", "org.shelf.music")
time.sleep(0.8)
shot("12-dock-menu")
ui.key(ui.DOWN, 0.2)
did("music", "Dock menu > Play", lambda: ui.key(ui.RETURN, 0.8), ["PlayPause"], "web")
tell("web", "status Paused")
n = len(app_calls())
ui.shell("OpenMenuAt", 1)
time.sleep(0.5)
ui.key(103, 0.2)
ui.key(ui.RETURN, 1)
ui.check("Quit Music closes its window", "close" in app_calls()[n:], app_calls()[n:])

# ---- a player that hangs, dies
players["music"].send_signal(19)
ui.key(KEYS["playpause"], 3)
did("web", "Music hangs: after its time-out the next player gets the keys", lambda: ui.key(KEYS["next"]), ["Next"])
players["music"].send_signal(18)
players["music"].kill()
players["web"].kill()
time.sleep(1.5)
shot("13-players-gone")
for p in players.values():
    p.wait()
ui.quit_apps("shelf-calculator", "shelf-keycatcher")
ui.finish()
