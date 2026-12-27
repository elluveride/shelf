#!/usr/bin/env python3
"""Music as an app among the others: real Zen and a song on YouTube Music, not signed in, in the nested session. Closing without
a tile and every way back, the yellow light beside it, a shell that restarts or is gone, the MiniPlayer, every item of the menus
and every shortcut, the banner, a crash, quitting and logging out while the window is closed.
  UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> MUSIC_SCRIPT=music-app.py tools/dev/music-real.sh <out> dark|light
MUSIC_PARTS="closing mini ...": only these. MUSIC_LOCK=1: a really locked screen with the window closed, nothing else (stand-in
greeter, no password). MUSIC_STANDIN=1: music-page-standin.js in the page instead of page.js, also used while there is none; it
writes down what it is asked, and only then is each command checked. With the real page.js the part `joined` runs instead: menus and
shortcuts through the shell to YouTube's page, and what it answers."""
import json
import os
import signal
import socket
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402
from music_probe import Probe  # noqa: E402
from PIL import Image, ImageChops  # noqa: E402

MODE, TEST = sys.argv[1], os.environ["MUSIC_TEST"]
PROFILE, RUN = TEST + "/shelf-music", os.environ["XDG_RUNTIME_DIR"]
STANDIN = os.environ.get("MUSIC_STANDIN") == "1"
APP = "app.zen_browser.zen.org.shelf.music"
CTRL, SHIFT, ALT, META, SPACE, UP, DOWN, HOME, END = 29, 42, 56, 125, 57, 103, 108, 102, 107
KEYS = {"playpause": 164, "next": 163, "previous": 165}
PLACE = [200, 110, 1000, 640]
W, H = json.loads(ui.kwin_js("const g = workspace.activeScreen.geometry; print(JSON.stringify([g.width, g.height]))"))
ANY = 'for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music") && w.caption == "Music") '


def wait(cond, secs=8.0):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.2)
    return False


def chord(*codes, settle=0.7):
    *mods, k = codes
    cmd = []
    for m in mods:
        cmd += ["keydown", m]
    cmd += ["key", k]
    for m in reversed(mods):
        cmd += ["keyup", m]
    ui.pointer(*cmd)
    time.sleep(settle)


def music():
    """What KWin says of Music's window; None: there is none."""
    out = ui.kwin_js(ANY + "{ const g = w.frameGeometry; print(JSON.stringify({ min: w.minimized, skip: w.skipSwitcher, full: w.fullScreen, "
                           "at: [g.x, g.y, g.width, g.height], front: w === workspace.activeWindow })); }")
    rows = [json.loads(x) for x in out.splitlines() if x.startswith("{")]
    return rows[0] if rows else None


def is_open():
    m = music()
    return bool(m) and not m["min"] and not m["skip"]


def is_closed():
    m = music()
    return bool(m) and m["min"] and m["skip"]


def is_tile():
    m = music()
    return bool(m) and m["min"] and not m["skip"]


def back(place=None):
    """Open again, in front and where it was."""
    ok = wait(lambda: is_open() and music()["front"])
    return ok and music()["at"] == (place or PLACE)


def prop(name):
    names = subprocess.run(["busctl", "--user", "list", "--no-legend"], capture_output=True, text=True).stdout
    names = [x.split()[0] for x in names.splitlines() if x.startswith("org.mpris.MediaPlayer2.")]
    if not names:
        return None
    out = subprocess.run(["busctl", "--user", "--json=short", "get-property", names[0], "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", name],
                         capture_output=True, text=True).stdout
    return json.loads(out)["data"] if out else None


def playing():
    return prop("PlaybackStatus") == "Playing"


def position():
    return (prop("Position") or 0) / 1e6


def goes_on():
    """The song really runs, not only its status."""
    a = position()
    time.sleep(1.5)
    return playing() and position() != a


def zens():
    found = []
    for d in os.listdir("/proc"):
        try:
            args = open(f"/proc/{d}/cmdline", "rb").read().split(b"\0") if d.isdigit() else [b""]
        except OSError:
            continue
        if args[0] in (b"/app/zen/zen", b"/app/zen/zen-bin") and PROFILE.encode() in args:
            found.append(int(d))
    return found


def cli(*args):
    return subprocess.run(["shelf-music", *args], capture_output=True, text=True, timeout=120).returncode


def tiles():
    """The Dock's tiles, by name, with their middle on the screen."""
    dock = ui.kwin_js('for (const w of workspace.windowList()) if (!w.deleted && w.resourceClass.includes("shelf") && w.frameGeometry.width === ' + str(W) +
                      ' && w.frameGeometry.y > 200 && w.frameGeometry.y + w.frameGeometry.height === ' + str(H) + ') print(w.frameGeometry.y)')
    top = float(dock.splitlines()[-1]) if dock else 0
    out = []
    for _, role, name, _, box in a11y.walk(a11y.app("shelf-shell")):
        if "button" in role and name and box[2] and box[1] + top > H - 120 and box[2] < 90:
            out.append((name, (box[0] + box[2] / 2, top + box[1] + box[3] / 2)))
    return out


def dock_click(name="Music"):
    at = [p for n, p in tiles() if n.split(",")[0] == name]
    if not at:
        print("info no tile called", name, tiles(), flush=True)
        return
    ui.click(*at[0], 1.2)
    ui.move(W / 2, 60)


def light(n):
    m = music()["at"]
    ui.click(m[0] + 26 + 23 * n, m[1] + 26, 1.5)


def shot(name):
    return ui.capture(f"{MODE}-app-{name}")


def calculator():
    ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass === "org.shelf.calculator") workspace.activeWindow = w')
    time.sleep(0.6)


page = None


def host():
    """Whose page it is, asked of the browser: a page on its way out may never answer."""
    return page.ask("return Services.wm.getMostRecentWindow('navigator:browser').gBrowser.selectedBrowser.currentURI.spec.split('/')[2] || ''", "")


def song(secs=180):
    """A song plays, no advert: those can't be steered. Skipped where YouTube offers it."""
    end = time.time() + secs
    while time.time() < end:
        if not page.ask("return !!document.querySelector('.ad-showing')"):
            return wait(playing, 20)
        skip = page.place(".ytp-skip-ad-button, .ytp-ad-skip-button-modern, .ytp-ad-skip-button") if is_open() else None
        if skip:
            at = music()["at"]
            ui.click(at[0] + skip[0], at[1] + skip[1], 1)
        time.sleep(1)
    return False


def start():
    global page
    rc = cli()
    ok = rc == 0 and wait(lambda: music() is not None, 40) and wait(playing, 60)
    ui.kwin_js(ANY + "w.frameGeometry = { x: %d, y: %d, width: %d, height: %d }" % tuple(PLACE))
    time.sleep(3)
    page = Probe(PROFILE)
    return ok


def got():
    return (page.ask("return document.documentElement.dataset.shelfGot || ''") or "").split()


def asked(act, settle=0.8):
    n = len(got())
    act()
    time.sleep(settle)
    return got()[n:]


# ---------------------------------------------------------------- the parts

def closing():
    names = [n for n, _ in tiles()]
    print("info tiles", names, flush=True)
    shot("1-open")
    light(0)
    ui.check("the red light: the window is gone", wait(is_closed), music())
    ui.check("... and the music goes on", goes_on(), prop("PlaybackStatus"))
    ui.check("... with no tile in the Dock", [n for n, _ in tiles()] == names, tiles())
    shot("2-closed")
    dock_click()
    ui.check("the Dock brings it back where it was", back(), music())
    for mod, name in ((CTRL, "Ctrl"), (META, "Super")):
        chord(mod, 17)
        ui.check(f"Cmd+W as {name} closes it too", wait(is_closed) and playing(), music())
        rc = cli()
        ui.check("... and `shelf-music` (Spotlight) brings it back", rc == 0 and back(), music())
    chord(CTRL, ALT, 17)
    ui.check("Opt+Cmd+W, Close All: closed, not ended", wait(is_closed) and playing(), music())
    dock_click()
    back()
    light(1)
    ui.check("the yellow light makes a tile", wait(is_tile) and len(tiles()) == len(names) + 1 and playing(), (music(), tiles()))
    shot("3-minimized")
    dock_click()
    ui.check("... and it comes back", back(), music())
    chord(META, 50)
    ui.check("Cmd+M too", wait(is_tile) and len(tiles()) == len(names) + 1, music())
    dock_click()
    back()
    # Mission Control shows open windows only
    calculator()
    light(0)
    for what, name in (("Shelf Mission Control", "4-mission-control"), ("Shelf App Expose", "5-expose")):
        subprocess.run(["gdbus", "call", "--session", "--dest", "org.kde.kglobalaccel", "--object-path", "/component/kwin", "--method",
                        "org.kde.kglobalaccel.Component.invokeShortcut", what], stdout=subprocess.DEVNULL)
        time.sleep(1.5)
        shot(name)
        ui.key(ui.ESC, 1)
    ui.check("still closed after Mission Control", is_closed(), music())
    ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass === "org.shelf.calculator") workspace.activeWindow = w')
    time.sleep(0.6)
    choose(1, rows("app", STATE, "Calculator", ""), "Show All")
    ui.check("Show All leaves a closed window closed", is_closed(), music())
    ui.shell("DockMenu", "org.shelf.music")
    time.sleep(0.8)
    shot("6-dock-menu-closed")
    ui.shell("CloseAll")
    time.sleep(0.5)
    dock_click()
    back()
    choose(1, rows("app", STATE), "Hide Music")
    ui.check("Hide Music: gone, no tile, playing", music()["min"] and [n for n, _ in tiles()] == names and playing(), (music(), tiles()))
    dock_click()
    ui.check("... and the Dock shows it", back(), music())
    # full screen: the window leaves its Space
    ui.kwin_js(ANY + "w.fullScreen = true")
    time.sleep(1.5)
    chord(CTRL, 17, settle=1.5)
    ui.check("closed out of full screen", wait(is_closed) and playing(), music())
    dock_click()
    ui.check("... it comes back as a window", wait(lambda: is_open() and not music()["full"]), music())
    print("info after full screen at", music()["at"], flush=True)
    ui.kwin_js(ANY + "w.frameGeometry = { x: %d, y: %d, width: %d, height: %d }" % tuple(PLACE))
    time.sleep(0.8)


def covered():
    """Nobody sees it below a larger window: the page sleeps, the music doesn't. Awake again however it is uncovered."""
    qml = RUN + "/cover.qml"
    with open(qml, "w") as f:
        f.write('import QtQuick\nimport QtQuick.Window\nWindow { visible: true; width: 1440; height: 860; title: "cover"; color: "#ffffff" }\n')
    window = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    over = 'for (const w of workspace.windowList()) if (w.caption == "cover") '
    place = over + "{ w.frameGeometry = { x: %d, y: 30, width: 1440, height: 860 }; workspace.activeWindow = w }"

    def asleep():
        return page.ask("return document.visibilityState") == "hidden"

    def endless():
        return page.ask("return document.getAnimations().filter(a => a.playState == 'running' && a.effect.getComputedTiming().iterations == Infinity).length")

    try:
        moving = endless()
        ui.check("another window is over it", wait(lambda: "yes" in ui.kwin_js(over + "print('yes')"), 10))
        ui.kwin_js(place % 0)
        ui.check("covered: the page sleeps", wait(asleep), music())
        ui.check("... and the music goes on", goes_on(), prop("PlaybackStatus"))
        ui.check("... nothing moves for ever on the picture that is kept", endless() == 0, endless())
        ui.kwin_js(place % (music()["at"][0] + 40))
        ui.check("a strip of it shows: awake", wait(lambda: not asleep(), 3), music())
        ui.check("... and what moved moves again", wait(lambda: endless() >= min(moving, 1), 3), (moving, endless()))
        ui.kwin_js(place % 0)
        ui.check("covered again: asleep", wait(asleep), music())
        dock_click()
        ui.check("the Dock brings it to the front, awake", wait(lambda: not asleep(), 3), music())
        shot("covered-back")
        ui.kwin_js(place % 0)
        wait(asleep)
        ui.kwin_js(over + "w.minimized = true")
        ui.check("the other one goes to the Dock: awake", wait(lambda: not asleep(), 3), music())
        ui.kwin_js(over + "w.minimized = false")
        ui.kwin_js(place % 0)
        wait(asleep)
    finally:
        window.terminate()
        window.wait()
    ui.check("the other one closes: awake", wait(lambda: not asleep(), 3), music())


def shell_restart():
    """The shell starts anew, and then is gone, while the window is closed."""
    names = [n for n, _ in tiles()]
    light(0)
    wait(is_closed)
    log = open(f"{ui.OUT}/{MODE}-shell-again.log", "w")
    shelf = os.environ["XDG_RUNTIME_DIR"].rsplit("/", 1)[0] + "/prefix/bin/shelf-shell"
    p = subprocess.Popen([shelf, "--replace", "--" + MODE], stdout=log, stderr=log, start_new_session=True, env=dict(os.environ, QT_FORCE_STDERR_LOGGING="1"))
    time.sleep(8)
    ui.check("a new shell knows it is closed: no tile", is_closed() and [n for n, _ in tiles()] == names, (music(), tiles()))
    dock_click()
    ui.check("... and brings it back", back(), music())
    ui.check("... and hears Music again", music_menu_ready(), "")
    light(0)
    ui.check("... and closes it", wait(is_closed), music())
    p.kill()
    p.wait()
    time.sleep(1)
    rc = cli()
    ui.check("without a shell `shelf-music` still brings it back", rc == 0 and back(), music())
    light(0)
    ui.check("without a shell the red light minimizes: never out of reach", wait(is_tile, 4) and playing(), music())
    subprocess.Popen([shelf, "--" + MODE], stdout=log, stderr=log, start_new_session=True)
    time.sleep(8)
    ui.check("the next shell shows its tile", len(tiles()) == len(names) + 1, tiles())
    dock_click()
    ui.check("... and brings it back", back(), music())


def mini():
    song()
    at = '''for (const w of workspace.windowList()) if (!w.deleted && w.resourceClass.includes("shelf") && w.frameGeometry.width === %d && w.frameGeometry.height === %d) print("S")''' % (W, H)
    before = ui.kwin_js(at).count("S")
    there = lambda: ui.kwin_js(at).count("S") > before  # noqa: E731
    chord(META, ALT, 50, settle=1.5)
    ui.check("Opt+Cmd+M: the MiniPlayer stands in for the window", there() and is_closed() and playing(), music())
    shot("7-mini")
    t = json.load(open(f"{ui.HERE}/../../design/tokens.json"))["metrics"]["miniPlayer"]
    x, y = W - t["width"] - t["edge"] / 2, 28 + t["edge"]
    row = y + t["padding"] + t["art"] - t["transportHeight"] / 2
    mid = x + t["padding"] + t["art"] + t["gap"] + (t["width"] - 2 * t["padding"] - t["art"] - t["gap"]) / 2
    ui.click(mid, row, 1.2)
    ui.check("its pause button", prop("PlaybackStatus") == "Paused", prop("PlaybackStatus"))
    ui.key(SPACE, 1.2)
    ui.check("Space, as it has the keyboard", playing(), prop("PlaybackStatus"))
    was = position()
    # the side of the line it isn't on (the test's song: 3:33)
    ui.click(x + t["width"] * (0.75 if was < 106 else 0.25), y + t["padding"] + t["art"] + t["progressTop"] + 9, 1.5)
    ui.check("a click on the time line seeks", abs(position() - was) > 10, (was, position()))
    ui.move(x + 40, y + 60)
    time.sleep(0.5)
    shot("8-mini-hover")
    ui.pointer("drag", x + 200, y + 8, 300, 500, 25)
    time.sleep(1)
    shot("9-mini-dragged")
    before_quit = ui.active_window()
    chord(CTRL, 17, settle=1.5)
    ui.check("Cmd+W: the window is back, the MiniPlayer gone", not there() and back(), (music(), before_quit))
    ui.shell("OpenMenuAt", 8)
    time.sleep(0.7)
    shot("10-window-menu")
    pick("Window", "Switch to MiniPlayer", opened=True)
    ui.check("Window > Switch to MiniPlayer", wait(there) and is_closed(), music())
    im = Image.open(shot("11-mini-again")).convert("RGB").crop((100, 492, 420, 600))
    ui.check("... where it was left", len(set(im.resize((40, 14)).getdata())) > 40)
    dock_click()
    ui.check("the Dock's click brings the window, and there is only one of the two", back() and wait(lambda: not there()), music())
    chord(META, ALT, 50, settle=1.5)
    calculator()
    ui.click(110, 540, 0.8)
    chord(CTRL, ALT, 17, settle=1.5)
    ui.check("Opt+Cmd+W in the MiniPlayer: Music's window, and the app behind it stays", back() and not there() and ui.window("org.shelf.calculator", 1), music())
    chord(META, ALT, 50, settle=1.5)
    calculator()
    ui.click(110, 540, 0.8)      # its background takes the keyboard
    chord(META, 16, settle=2)
    ui.check("Cmd+Q in the MiniPlayer ends Music, not the app behind it", wait(lambda: music() is None and not zens(), 15) and ui.window("org.shelf.calculator", 1), ui.active_window())
    ui.check("... and the MiniPlayer goes with it", wait(lambda: not there()))
    start()


STATE = {"ready": True, "signedIn": False, "page": "home", "shuffle": False, "repeat": "off", "liked": False, "lyrics": False, "upNext": False, "volume": 50, "fullPlayer": False}
MENUS = f"{ui.HERE}/../../shell/menubar/Menus.js"
TITLES = ["File", "Edit", "Song", "View", "Controls", "Account", "Window", "Help"]


def rows(menu, state, app="Music", kind="music"):
    code = """const fs = require("fs"); const [file, menu, state, app, kind] = process.argv.slice(1);
        const M = new Function(fs.readFileSync(file, "utf8").replace(".pragma library", "") + "; return { items }")();
        console.log(JSON.stringify(M.items(menu, app, "", null, kind, { available: true, playing: true, canPlayPause: true, canNext: true, canPrevious: true }, false, JSON.parse(state), false)))"""
    return json.loads(subprocess.run(["node", "-e", code, MENUS, menu, json.dumps(state), app, kind], capture_output=True, text=True, check=True).stdout)


def steps(items, text):
    """How often Down has to be pressed until `text` is selected."""
    usable = [i.get("text") for i in items if not i.get("separator") and not i.get("disabled") and not i.get("search")]
    return usable.index(text) + 1


def pick(menu, *path, state=None, opened=False):
    """By keyboard: opens the menu and chooses the item, through submenus."""
    choose(0 if opened else TITLES.index(menu) + 2, rows(menu, state or STATE), *path)


def choose(number, items, *path):
    if number:
        ui.shell("OpenMenuAt", number)
        time.sleep(0.5)
    for n, text in enumerate(path):
        # a submenu opened with Return has its first item selected already
        for _ in range(steps(items, text) - (1 if n else 0)):
            ui.key(DOWN, 0.06)
        ui.key(ui.RETURN, 0.3)
        items = next(i for i in items if i.get("text") == text).get("children") or []
    time.sleep(0.9)


def music_menu_ready():
    """Song > Favorite can be chosen only when the page has spoken to the shell."""
    if not STANDIN:
        return True
    n = len(got())
    pick("Song", "Favorite")
    done = got()[n:] == ["like"]
    if done:
        pick("Song", "Favorite")
    return done


def menus():
    for i, t in enumerate(["Music"] + TITLES):
        ui.shell("OpenMenuAt", i + 1)
        time.sleep(0.5)
        shot(f"menu-{t.lower()}")
    ui.shell("CloseAll")
    time.sleep(0.4)
    state = dict(STATE)
    for menu in TITLES:
        def leaves(items, path=()):
            for i in items:
                if i.get("children") and not i.get("disabled"):
                    yield from leaves(i["children"], path + (i["text"],))
                elif i.get("action") and not i.get("disabled"):
                    yield path + (i["text"],), i["action"]
        for path, action in list(leaves(rows(menu, state))):
            kind, _, what = action.partition(":")
            name = " > ".join((menu,) + path)
            if kind == "music-page":
                r = asked(lambda: pick(menu, *path, state=state))
                ui.check(name, r == [what], r)
                flag = {"like": "liked", "lyrics": "lyrics", "up-next": "upNext", "full-player": "fullPlayer"}.get(what)
                if flag:
                    state[flag] = not state[flag]
                    if what == "lyrics":
                        ui.shell("OpenMenuAt", TITLES.index("View") + 2)
                        time.sleep(0.5)
                        shot("menu-view-ticked")
                        ui.shell("CloseAll")
                        time.sleep(0.4)
            elif kind == "music" and what == "playpause":
                pick(menu, *path, state=state)
                ok = not playing()
                pick(menu, *path, state=state)
                ui.check(name, ok and playing(), prop("PlaybackStatus"))
            elif kind == "music":
                a = page.ask("return location.href") if what == "next" else position()
                pick(menu, *path, state=state)
                ui.check(name, wait(lambda: page.ask("return location.href") != a, 10) if what == "next" else True, a)
                time.sleep(4)
                wait(playing, 20)
            elif kind == "music-close":
                pick(menu, *path, state=state)
                ui.check(name, wait(is_closed) and playing(), music())
                dock_click()
                back()
            elif kind == "minimize":
                pick(menu, *path, state=state)
                ui.check(name, wait(is_tile), music())
                dock_click()
                back()
            elif kind in ("zoom", "fullscreen"):
                pick(menu, *path, state=state)
                ui.check(name, wait(lambda: music()["at"] != PLACE and (kind == "zoom" or music()["full"])), music())
                time.sleep(0.8)
                pick(menu, *path, state=state)
                ui.check(name + " again", back(), music())
            elif kind == "music-show":
                pick(menu, *path, state=state)
                ui.check(name, is_open(), music())
    page.ask("window.dispatchEvent(new window.Event('shelf-signed-in'))")
    time.sleep(0.6)
    state["signedIn"] = True
    for name, what in (("Recently Added", "recently-added"), ("Artists", "artists"), ("Albums", "albums"), ("Songs", "songs"), ("Playlists", "playlists")):
        a = asked(lambda: pick("View", "Go To", name, state=state))
        ui.check(f"signed in: View > Go To > {name}", a == ["go:" + what], a)
    a = asked(lambda: pick("Controls", "Repeat", "One", state=state), 1.5)
    ui.check("Controls > Repeat > One: the button is pressed twice", a == ["repeat", "repeat"], a)
    ui.shell("OpenMenuAt", TITLES.index("Controls") + 2)
    time.sleep(0.4)
    for _ in range(steps(rows("Controls", state), "Repeat")):
        ui.key(DOWN, 0.05)
    ui.key(ui.RETURN, 0.6)
    shot("menu-repeat-one")
    ui.shell("CloseAll")
    time.sleep(0.4)
    a = asked(lambda: pick("Controls", "Shuffle", "On", state=state))
    ui.check("Controls > Shuffle > On", a == ["shuffle"], a)
    a = asked(lambda: pick("Controls", "Shuffle", "On", state=state))
    ui.check("... once it is on nothing more", a == [], a)
    a = asked(lambda: pick("Controls", "Shuffle", "Off", state=state))
    ui.check("Controls > Shuffle > Off", a == ["shuffle"], a)
    a = asked(lambda: pick("Controls", "Repeat", "Off", state=state), 1.5)
    ui.check("Controls > Repeat > Off", a == ["repeat"], a)
    a = asked(lambda: pick("Controls", "Repeat", "All", state=state), 1.5)
    ui.check("Controls > Repeat > All", a == ["repeat"], a)
    # Edit works on the page's text field
    page.ask("const i = document.createElement('input'); i.id = 'mine'; i.value = 'some text'; i.style = 'position:fixed;z-index:99999;top:200px;left:300px'; document.body.append(i); i.focus(); i.select()")
    value = lambda: page.ask("return document.getElementById('mine').value")  # noqa: E731
    for item, want in (("Cut", ""), ("Undo", "some text"), ("Redo", ""), ("Paste", "some text")):
        pick("Edit", item, state=state)
        ui.check(f"Edit > {item}", value() == want, value())
    page.ask("const i = document.getElementById('mine'); i.setSelectionRange(0, 0)")
    pick("Edit", "Select All", state=state)
    ui.check("Edit > Select All", page.ask("const i = document.getElementById('mine'); return i.selectionEnd - i.selectionStart") == 9)
    pick("Edit", "Copy", state=state)
    ui.check("Edit > Copy", value() == "some text")
    a = asked(lambda: [chord(CTRL, k, settle=0.2) for k in (38, 33, 22)] + [ui.key(SPACE)])
    ui.check("in a text field the shortcuts are the field's", a == [] and playing() and value() == " ", (a, prop("PlaybackStatus"), value()))
    page.ask("document.getElementById('mine').remove()")
    page.ask("location.reload()")   # the stand-in is signed out again
    time.sleep(6)
    pick("Account", "Sign In…")
    ui.check("Account > Sign In opens Google's page, left at that", wait(lambda: host() == "accounts.google.com", 20))
    shot("menu-signing-in")
    cli("--home")
    ui.check("... and Back to Music", wait(lambda: host() == "music.youtube.com", 20))
    cli("--quit")   # nothing plays on the home page: a song again
    start()


def shortcuts():
    page.ask("document.activeElement?.blur()")
    for mod, name in ((CTRL, "Ctrl"), (META, "Super")):
        for code, want in ((38, "current-song"), (33, "search"), (22, "up-next")):
            page.ask("document.activeElement?.blur()")
            a = asked(lambda: chord(mod, code))
            ui.check(f"Cmd+{want} as {name}", a == [want], a)
    page.ask("document.activeElement?.blur()")
    a = asked(lambda: chord(CTRL, SHIFT, 33))
    ui.check("Shift+Cmd+F: the full-screen player", a == ["full-player"], a)
    chord(CTRL, SHIFT, 33)
    song()
    time.sleep(0.4)
    ui.key(SPACE, 1.2)
    ui.check("Space pauses", prop("PlaybackStatus") == "Paused", prop("PlaybackStatus"))
    ui.key(SPACE, 1.2)
    ui.check("... and plays, once each time", playing(), prop("PlaybackStatus"))
    # keyd's Cmd+Up, Down, Right, Left
    a = asked(lambda: [chord(CTRL, HOME), chord(CTRL, END)])
    ui.check("Cmd+Up and Cmd+Down as keyd sends them", a == ["volume-up", "volume-down"], a)
    href = page.ask("return location.href")
    chord(END)
    ui.check("Cmd+Right as keyd sends it: the next song", wait(lambda: page.ask("return location.href") != href, 10), href)
    time.sleep(5)
    song()
    time.sleep(5)
    href, was = page.ask("return location.href"), position()
    chord(HOME)
    ui.check("Cmd+Left: the song from its start, or the one before", wait(lambda: page.ask("return location.href") != href or position() < was, 6), (was, position()))
    song()
    # the arrows themselves: music-guard.py. Without keyd KWin has Super with an arrow (window tiling)


def joined():
    """The shell's menus and keys, the real page.js and YouTube's page (not signed in): read on a second line to the companion."""
    line = socket.socket(socket.AF_UNIX)
    line.connect(RUN + "/app/app.zen_browser.zen/shelf-music.sock")
    line.setblocking(False)
    said = {"text": b"", "state": None}

    def state():
        try:
            said["text"] += line.recv(65536)
        except BlockingIOError:
            pass
        *lines, said["text"] = said["text"].split(b"\n")
        for x in lines:
            said["state"] = json.loads(x).get("state", said["state"])
        return dict(said["state"] or {})

    def seen(name, act, cond):
        before = state()
        act()
        ui.check("real page: " + name, wait(lambda: cond(before, state()), 6), {k: (before.get(k), v) for k, v in state().items() if before.get(k) != v} or state())
        time.sleep(1)

    def known():
        return {"ready": True, **{k: v for k, v in state().items() if v is not None}}

    song()
    wait(lambda: state().get("volume") is not None, 15)
    print("info the page says", state(), flush=True)
    ui.check("real page: not signed in, and it says so", state().get("signedIn") is False, state())
    if state().get("fullPlayer"):   # a song's address opens it; there Lyrics and Up Next only change what is beside the cover
        seen("Shift+Cmd+F leaves the full player", lambda: chord(CTRL, SHIFT, 33), lambda a, b: b.get("fullPlayer") is False)
    for name, key in (("Show Lyrics", "lyrics"), ("Show Up Next", "upNext")):
        for want in (True, False):
            seen(f"View > {name}: {want}", lambda: pick("View", name, state=known()), lambda a, b, k=key, w=want: b.get(k) is w)
            if want:
                ui.shell("OpenMenuAt", TITLES.index("View") + 2)
                time.sleep(0.5)
                shot("joined-" + key.lower())
                ui.shell("CloseAll")
                time.sleep(0.4)
    seen("Cmd+U", lambda: chord(CTRL, 22), lambda a, b: b.get("upNext") is True)
    seen("Cmd+U again", lambda: chord(CTRL, 22), lambda a, b: b.get("upNext") is False)
    seen("Decrease Volume", lambda: pick("Controls", "Decrease Volume", state=known()), lambda a, b: b["volume"] < a["volume"])
    seen("Increase Volume", lambda: pick("Controls", "Increase Volume", state=known()), lambda a, b: b["volume"] > a["volume"])
    seen("Cmd+Down", lambda: chord(CTRL, END), lambda a, b: b["volume"] < a["volume"])
    seen("Cmd+Up", lambda: chord(CTRL, HOME), lambda a, b: b["volume"] > a["volume"])
    if state().get("repeat") is not None:
        for mode in ("One", "Off", "All"):
            if state()["repeat"] != mode.lower():
                seen(f"Repeat > {mode}", lambda: pick("Controls", "Repeat", mode, state=known()), lambda a, b, m=mode: b.get("repeat") == m.lower())
    if state().get("shuffle") is not None:
        for mode in ("On", "Off"):
            if state()["shuffle"] != (mode == "On"):
                seen(f"Shuffle > {mode}", lambda: pick("Controls", "Shuffle", mode, state=known()), lambda a, b, m=mode: b.get("shuffle") is (m == "On"))
    seen("Go To > New", lambda: pick("View", "Go To", "New", state=known()), lambda a, b: b.get("page") == "explore")
    seen("Go To > Home", lambda: pick("View", "Go To", "Home", state=known()), lambda a, b: b.get("page") == "home")
    seen("Full Screen Player", lambda: pick("Window", "Full Screen Player", state=known()), lambda a, b: b.get("fullPlayer") is True)
    shot("joined-full")
    seen("... and back", lambda: chord(CTRL, SHIFT, 33), lambda a, b: b.get("fullPlayer") is False)
    chord(CTRL, 33)
    at = page.ask("return document.activeElement.localName + '|' + !!document.activeElement.closest('ytmusic-search-box')")
    ui.check("real page: Cmd+F: the search field has the keyboard", at == "input|true", at)
    ui.key(SPACE, 0.6)
    ui.check("real page: ... and Space is a space there", playing(), prop("PlaybackStatus"))
    ui.key(ui.ESC, 0.5)
    page.ask("document.activeElement?.blur()")
    line.close()


def banner():
    names = [n for n, _ in tiles()]
    conf = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
    chord(CTRL, 17)
    wait(is_closed)
    calculator()
    empty = Image.open(shot("12-no-banner")).convert("RGB").crop((W - 380, 30, W, 130))
    ui.key(KEYS["next"], 5)
    off = Image.open(shot("12-no-banner")).convert("RGB").crop((W - 380, 30, W, 130))
    ui.check("off by default: no banner", ImageChops.difference(empty, off).getbbox() is None)
    text = open(conf).read()
    with open(conf, "w") as f:
        f.write(text + "\n[Music]\nsongBanners=true\n")
    time.sleep(1)
    wait(playing, 30)
    seen = False
    ui.key(KEYS["next"], 0.5)
    for _ in range(20):
        on = Image.open(shot("13-banner")).convert("RGB").crop((W - 380, 30, W, 130))
        if ImageChops.difference(empty, on).getbbox():
            seen = True
            time.sleep(0.8)
            shot("13-banner")
            break
        time.sleep(0.4)
    ui.check("switched on: a banner for the new song", seen)
    ui.click(W - 200, 75, 1.5)
    ui.check("a click on it opens Music", back(), music())
    time.sleep(1)
    wait(playing, 30)
    empty = Image.open(shot("14-front")).convert("RGB").crop((W - 380, 30, W, 100))
    ui.key(KEYS["next"], 4)
    on = Image.open(shot("14-front")).convert("RGB").crop((W - 380, 30, W, 100))
    ui.check("none while Music is in front", ImageChops.difference(empty, on).getbbox() is None or not is_open())
    print("info", names, flush=True)


def endings():
    """Crash, Quit and logout with the window closed: never a Music that plays and can't be reached."""
    names = [n for n, _ in tiles()]
    ui.kwin_js(ANY + "workspace.activeWindow = w")
    light(0)
    wait(is_closed)
    for pid in zens():
        os.kill(pid, signal.SIGKILL)
    ui.check("a crash while closed: no window, no player, no Zen left", wait(lambda: music() is None and prop("PlaybackStatus") is None and not zens(), 10), (music(), zens()))
    time.sleep(1.5)
    shot("15-crashed")
    ui.check("... it opens again from the Dock's tile", start_from_dock(), music())
    light(0)
    wait(is_closed)
    ui.shell("DockMenu", "org.shelf.music")
    time.sleep(0.8)
    ui.key(UP, 0.2)
    ui.key(ui.RETURN, 1)
    ui.check("the Dock's Quit ends it while closed", wait(lambda: not zens() and music() is None, 15), zens())
    start()
    light(0)
    wait(is_closed)
    ui.check("`shelf-music --quit` too", cli("--quit") == 0 and not zens(), zens())
    start()
    light(0)
    wait(is_closed)
    chord(META, 16)
    time.sleep(1)
    print("info Cmd+Q with another app in front:", bool(zens()), ui.active_window(), flush=True)
    if not zens():
        start()
        light(0)
        wait(is_closed)
    t = time.time()
    ui.kwin_js("for (const w of workspace.windowList()) if (w.normalWindow) w.closeWindow()")
    ended = wait(lambda: not zens(), 20)
    ui.check("logging out while closed: Zen ends by itself", ended, f"{time.time() - t:.1f} s")
    marks = json.load(open(PROFILE + "/sessionCheckpoints.json"))
    ui.check("... having written its profile", marks.get("sessionstore-final-state-write-complete") and marks.get("profile-before-change"), marks)
    start()
    chord(META, 16, settle=2)
    ui.check("Cmd+Q ends it", wait(lambda: not zens(), 15), zens())
    print("info", names, flush=True)


def start_from_dock():
    dock_click()
    ok = wait(lambda: music() is not None, 40) and wait(playing, 60)
    ui.kwin_js(ANY + "w.frameGeometry = { x: %d, y: %d, width: %d, height: %d }" % tuple(PLACE))
    time.sleep(3)
    return ok


def saver(method):
    return subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.ScreenSaver", "--object-path", "/ScreenSaver", "--method",
                           "org.freedesktop.ScreenSaver." + method], capture_output=True, text=True, timeout=10).stdout


def locked():
    light(0)
    ui.check("closed and playing", wait(is_closed) and goes_on(), music())
    saver("Lock")
    time.sleep(4)
    ui.check("the screen is locked", "true" in saver("GetActive"))
    ui.check("the music goes on", goes_on())
    ui.key(KEYS["playpause"], 1.5)
    ui.check("locked and closed: the play key pauses", prop("PlaybackStatus") == "Paused", prop("PlaybackStatus"))
    ui.key(KEYS["playpause"], 1.5)
    ui.check("... and plays", playing(), prop("PlaybackStatus"))
    song = json.dumps(prop("Metadata").get("xesam:title"))
    ui.key(KEYS["next"], 1)
    ui.check("next is another song", wait(lambda: json.dumps((prop("Metadata") or {}).get("xesam:title")) != song, 20), song)
    ui.check("still locked", "true" in saver("GetActive"))
    ui.check("unlocked by the stand-in", wait(lambda: "false" in saver("GetActive"), 90))
    time.sleep(2)
    ui.check("... still closed, still there", is_closed() and wait(playing, 20), music())
    dock_click()
    ui.check("the Dock brings it back", back(), music())


if os.environ.get("MUSIC_LOCK") == "1":
    wait(lambda: "false" in saver("GetActive"), 100)   # KWin may lock a fresh session by itself; the stand-in opens it again
time.sleep(6)
ui.hold_pointer()
subprocess.Popen([f"{ui.BUILD}/bin/shelf-calculator"], start_new_session=True)
ui.window("org.shelf.calculator", 20)
ui.kwin_js('for (const w of workspace.windowList()) if (w.resourceClass === "org.shelf.calculator") { const g = w.frameGeometry; w.frameGeometry = { x: 1210, y: 300, width: g.width, height: g.height } }')
ui.check("Music opens and plays", start(), (music(), prop("PlaybackStatus")))
only = os.environ.get("MUSIC_PARTS", "").split()
for part in ([locked] if os.environ.get("MUSIC_LOCK") == "1" else [closing] + ([shortcuts, menus] if STANDIN else [joined]) + [covered, mini, banner, shell_restart, endings]):
    if only and part.__name__ not in only:
        continue
    print("--", part.__name__, flush=True)
    try:
        if music() is None:
            start()
        elif not is_open():
            cli()
        ui.kwin_js(ANY + "workspace.activeWindow = w")
        time.sleep(0.5)
        part()
    except Exception as e:  # noqa: BLE001  the other parts still count
        ui.check(part.__name__, False, repr(e))
cli("--quit")
log = open(PROFILE + "/zen.log", errors="replace").read()
ui.check("no page addresses in Zen's log", "watch?v=" not in log and "list=" not in log)
print("info zen says:", sorted({x[x.index("shelf-music:"):][:160] for x in log.splitlines() if "shelf-music:" in x})[:5], flush=True)
ids = [d for d in os.listdir(RUN + "/.flatpak") if d.isdigit()] if os.path.isdir(RUN + "/.flatpak") else []
for i in ids:   # this session's sandboxes only: its own XDG_RUNTIME_DIR lists them
    subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
ui.quit_apps("shelf-calculator", "shelf-shell")
ui.finish()
