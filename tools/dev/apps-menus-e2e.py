#!/usr/bin/env python3
"""The Apps view (programs that came with Shelf, Grid and List), Finder's menus over the desktop, menus of Flatpak Electron apps,
GTK header bars, Edit > Emoji & Symbols; with real pointer and keys in the nested KWin:
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHOT_APP_CMD='python3 tools/dev/apps-menus-e2e.py light appsview desktop electron gtk emoji' SHOT_APP_WAIT=400 SHOT_APP_EXITS=1 \\
  SHELL_WRAP="env PATH=OUT/prefix/bin:$PATH" tools/dev/kwin-shot.sh build OUT light-run-apps-switcher
Without part names it does them all. Nothing is installed: the Flatpak is a stand-in in its own bwrap."""
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

os.environ["GSETTINGS_BACKEND"] = "keyfile"      # in the throwaway home: shelf-app-theme's change has to reach the GTK app
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
import a11y  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
PARTS = sys.argv[2:] or ["appsview", "desktop", "electron", "gtk", "emoji"]
home, CONFIG = Path(os.environ["HOME"]), Path(os.environ["XDG_CONFIG_HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ["PATH"] = f"{PREFIX}/bin:" + os.environ["PATH"]
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE")
FILE, EDIT, VIEW = 2, 3, 4
apps = []


def shot(name):
    return ui.capture(f"{MODE}-{name}")


def start(*cmd, **env):
    log = open(f"{ui.OUT}/{Path(cmd[0]).name}.log", "ab")
    apps.append(subprocess.Popen(cmd, env=os.environ | env, stdout=log, stderr=log))
    return apps[-1]


def end_apps():
    for p in apps:
        if p.poll() is None:
            p.terminate()
            p.wait(10)
    apps.clear()
    time.sleep(1)


def until(ok, wait=12):
    """what ok() returns once it is true (the machine may be busy), else its last answer"""
    end = time.time() + wait
    while not (got := ok()) and time.time() < end:
        time.sleep(0.4)
    return got


def conf():
    f = CONFIG / "shelf/shell.conf"
    return f.read_text() if f.exists() else ""


def seen(role=None):
    """names on the shell's screens, as a screen reader gets them"""
    return [(r, n) for _, r, n, *_ in a11y.walk(a11y.app("shelf-shell", 5)) if n and (role is None or r == role)]


def choose(menu, typed, picture=None):
    """opens the menu bar's menu by its place and chooses an item by typing its name"""
    ui.shell("OpenMenuAt", menu)
    time.sleep(0.8)
    if typed:
        ui.type_text(typed)
        time.sleep(0.3)
    if picture:
        shot(picture)
    if typed:
        ui.key(ui.RETURN, 1.2)


def differs(a, b, box):
    from PIL import ImageChops
    d = ImageChops.difference(*(Image.open(p).convert("RGB").crop(box) for p in (a, b))).convert("L")
    return sum(d.point(lambda v: 255 if v > 20 else 0).histogram()[255:])


def part_appsview():
    ui.shell("ToggleApps")
    time.sleep(2)
    grid = shot("apps-grid")
    names = until(lambda: {n for _, n in seen("list item")})
    ui.check("the Apps view shows Shelf's apps", {"Finder", "Calculator", "Terminal"} <= names, sorted(names)[:60])
    helpers = {"Konsole", "Kvantum Manager", "Qt Designer", "Qt Linguist", "CMake"} & names
    ui.check("and none of the programs that came along with Shelf", names and not helpers, helpers)
    ui.click(1440 // 2 + 260 - 46, 138 + 43, 1)          # "•••"
    menu = shot("apps-more")
    box = (700, 190, 1200, 330)
    ui.check("the ••• opens a menu", differs(grid, menu, box) > 2000, differs(grid, menu, box))
    ui.type_text("l")
    ui.key(ui.RETURN, 0.3)
    ui.check("List is written down", until(lambda: "view=list" in conf()))
    time.sleep(1)
    shot("apps-list")
    rows = [box for _, r, n, _, box in a11y.walk(a11y.app("shelf-shell", 5)) if r == "list item" and n in ("Calculator", "Finder")]
    ui.check("rows, one under the other", len(rows) >= 2 and rows[0][0] == rows[1][0] and rows[0][2] > 600, rows)
    ui.type_text("calc")
    time.sleep(0.6)
    shot("apps-list-search")
    ui.key(ui.RETURN, 0.5)
    ui.check("Return opens the first one", ui.window("org.shelf.calculator", 15))
    ui.quit_apps("shelf-calculator")
    time.sleep(1)
    ui.shell("ToggleApps")
    time.sleep(1)
    ui.type_text("konsole")
    time.sleep(0.6)
    shot("apps-konsole")
    ui.check("the search doesn't find Konsole either", not [n for _, n in seen("list item") if n == "Konsole"])
    ui.key(ui.ESC)
    ui.click(1440 // 2 + 260 - 46, 138 + 43, 1)
    ui.type_text("g")
    ui.key(ui.RETURN, 1)
    ui.check("and back to the grid", until(lambda: "view=list" not in conf()))
    ui.shell("CloseAll")      # the clicks that follow are for the desktop
    ui.check("the Apps view is closed", until(lambda: not seen("list item")))


def part_desktop():
    desktop = home.parent / "desktop"          # what kwin-shot.sh gives the shell for ~/Desktop
    for n in ("b.txt", "c.txt", "a.txt"):        # icons keep the order they came in until they are sorted
        (desktop / n).write_text(n)
        time.sleep(1.2)
    time.sleep(2)
    ui.click(500, 500, 1)
    start("shelf-finder", str(home))
    ui.window("org.shelf.finder", 20)
    time.sleep(1)
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.finder')) w.minimized = true")
    ui.click(300, 600, 1)
    choose(VIEW, "", "desktop-view")
    ui.shell("CloseAll")
    before = shot("desktop-unsorted")
    ui.shell("OpenMenuAt", VIEW)
    time.sleep(0.6)
    ui.type_text("sort")
    ui.key(ui.RETURN, 1.5)   # what is typed at once would still belong to "sort"
    ui.type_text("name")
    time.sleep(0.3)
    shot("desktop-view-sort")
    ui.key(ui.RETURN, 1.2)
    icons = (1340, 40, 1440, 360)
    moved = until(lambda: (n := differs(before, shot("desktop-sorted"), icons)) > 60 and n)
    ui.shell("OpenMenuAt", VIEW)
    time.sleep(0.6)
    ui.type_text("sort")
    ui.key(106, 0.6)        # Right: the submenu, with Name ticked now
    shot("desktop-view-sorted")
    ui.shell("CloseAll")
    ui.check("View > Sort By > Name sorts the desktop", moved, moved)
    choose(6, "", "desktop-window")
    ui.shell("CloseAll")
    choose(6, "bring")
    ui.check("Window > Bring All to Front", until(lambda: "org.shelf.finder" in ui.active_window()), ui.active_window())
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('org.shelf.finder')) w.minimized = true")
    ui.click(300, 600, 1)
    choose(7, "finder", "desktop-help")
    ui.check("Help > Finder Help", until(lambda: "Help" in ui.active_window()), ui.active_window())
    shot("desktop-help-window")
    end_apps()
    ui.quit_apps("shelf-finder")
    time.sleep(1)
    ui.click(300, 600, 1)
    choose(7, "finder")
    ui.check("also when Finder isn't running", ui.window("Finder Help", 15), ui.active_window())
    ui.check("without a Finder window", "1" == ui.kwin_js("print(workspace.windowList().filter(w => w.normalWindow && w.resourceClass.includes('org.shelf.finder')).length)").splitlines()[-1])
    ui.quit_apps("shelf-finder")
    time.sleep(1)


def flatpak(name, unpacked):
    """keycatcher in a sandbox of its own, laid out like Slack's Flatpak (app.asar) or VS Code's (unpacked)"""
    d = home / f"app-{name}"
    (d / "extra/resources/app").mkdir(parents=True)
    shutil.copy(f"{ui.BUILD}/bin/shelf-keycatcher", d / f"extra/{name}")
    if unpacked is True:
        (d / "extra/resources/app/package.json").write_text("{}")
    elif unpacked is False:
        (d / "extra/resources/app.asar").write_text("")
    (home / "flatpak-info").write_text(f"[Application]\nname={name}\n")
    binds = [x for p in ("/usr", "/etc", "/home", "/run", "/tmp", "/sys") for x in ("--bind", p, p)]
    log = open(f"{ui.OUT}/{name}.log", "wb")
    apps.append(subprocess.Popen(["bwrap", "--unshare-user", "--unshare-pid", *binds, "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib", "/lib64", "--proc", "/proc",
                                  "--dev-bind", "/dev", "/dev", "--ro-bind", str(d), "/app", "--ro-bind", str(home / "flatpak-info"), "/.flatpak-info", "--die-with-parent",
                                  f"/app/extra/{name}", "--app-id", f"com.example.{name}", "--title", name], stdout=log, stderr=log))
    ui.check(f"{name} is there", ui.window(f"com.example.{name}", 40))
    time.sleep(1)


def part_electron():
    for name, unpacked in (("slack", False), ("code", True), ("plain", None)):
        flatpak(name, unpacked)
        choose(VIEW, "", f"electron-{name}")
        ui.shell("CloseAll")
        choose(VIEW, "reload")
        got = until(lambda: "key Ctrl+R" in open(f"{ui.OUT}/{name}.log").read(), 8 if unpacked is not None else 2)
        ui.check(f"{name}: View > Reload {'is there' if unpacked is not None else 'is only for Electron'}", got == (unpacked is not None))
        end_apps()


GTK = """
import gi, sys
gi.require_version('Gtk', '3.0')
from gi.repository import Gtk, GLib
GLib.set_prgname('gtk.standin')
w = Gtk.Window(default_width=520, default_height=300)
b = Gtk.HeaderBar(title='GTK 3', subtitle='header bar', show_close_button=True)
b.pack_end(Gtk.Button(label='Button'))
w.set_titlebar(b)
w.add(Gtk.Label(label='text'))
w.connect('destroy', Gtk.main_quit)
w.connect('window-state-event', lambda w, e: print('state', int(e.new_window_state), flush=True))
w.show_all()
print(Gtk.Settings.get_default().props.gtk_decoration_layout, Gtk.Settings.get_default().props.gtk_theme_name, flush=True)
Gtk.main()
"""


def lights(path, x, y):
    """[(name, x, y)] of the round lights in the window's top bar"""
    im = Image.open(path).convert("RGB")
    want = {"close": lambda r, g, b: r > 220 and g < 160 and b < 160, "minimize": lambda r, g, b: r > 230 and 160 < g < 225 and b < 90, "zoom": lambda r, g, b: g > 170 and r < 160 and b < 130}
    out = {}
    for name, is_ in want.items():
        hits = [(i, j) for i in range(x, x + 520) for j in range(y, y + 60) if is_(*im.getpixel((i, j)))]
        if len(hits) > 60:
            out[name] = tuple((min(h[k] for h in hits) + max(h[k] for h in hits)) // 2 for k in (0, 1))
    return out


def part_gtk():
    subprocess.run(["gsettings", "reset", "org.gnome.desktop.wm.preferences", "button-layout"], check=True)
    env = {"GDK_BACKEND": "wayland"}
    off = start("python3", "-c", GTK, **env)
    ui.window("gtk.standin", 15)
    time.sleep(1)
    shot("gtk-off")
    end_apps()
    for step in ("enable",):
        subprocess.run(["shelf-app-theme", step], check=True)
    start("python3", "-c", GTK, **env)
    ui.window("gtk.standin", 15)
    ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('gtk.standin')) { const g = w.frameGeometry; w.frameGeometry = {x: 400, y: 200, width: g.width, height: g.height}; workspace.activeWindow = w }")
    time.sleep(1)
    x, y, *_ = map(int, ui.window("gtk.standin"))
    found = lights(shot("gtk-on"), x, y)
    ui.check("close, minimize, zoom at the left", len(found) == 3 and found["close"][0] < found["minimize"][0] < found["zoom"][0] < x + 90, found)
    if len(found) == 3:
        ui.check("23 apart, as on Shelf's own windows", all(abs(b[0] - a[0] - 23) <= 1 for a, b in ((found["close"], found["minimize"]), (found["minimize"], found["zoom"]))), found)
        ui.move(*found["close"])
        time.sleep(0.6)
        ui.capture(f"{MODE}-gtk-hover")
        ui.click(*found["zoom"], 1.2)
        big = ui.window("gtk.standin")
        ui.check("zoom zooms", big[2] > 1000, big)
        found = lights(shot("gtk-zoomed"), int(big[0]), int(big[1]))
        ui.click(*found["minimize"], 1.5)
        ui.check("minimize minimizes", "true" in ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('gtk.standin')) print(w.minimized)"))
        ui.kwin_js("for (const w of workspace.windowList()) if (w.resourceClass.includes('gtk.standin')) { w.minimized = false; workspace.activeWindow = w }")
        time.sleep(1.5)
        ui.click(*found["close"], 1.5)
        ui.check("close closes", apps[0].poll() is not None)
    subprocess.run(["shelf-app-theme", "disable"], check=True)
    now = subprocess.run(["gsettings", "get", "org.gnome.desktop.wm.preferences", "button-layout"], capture_output=True, text=True).stdout.strip()
    ui.check("turned off: as it was", now == "'appmenu:close'" and not (CONFIG / "gtk-3.0/settings.ini").exists(), now)
    end_apps()


def part_emoji():
    pic = home / "emoji.png"
    Image.new("RGB", (300, 200), "#48a").save(pic)
    for name, cmd, match in (("terminal", ["shelf-terminal", "-e", "cat"], "org.shelf.terminal"), ("preview", ["shelf-preview", str(pic)], "emoji.png"),
                             ("other", [f"{ui.BUILD}/bin/shelf-keycatcher", "--app-id", "other"], "other")):
        start(*cmd)
        ui.window(match, 20)
        time.sleep(1.5)
        before = shot(f"emoji-{name}-before")
        choose(EDIT, "emoji", f"emoji-{name}-menu")
        time.sleep(0.5)
        ui.type_text("thumbs up")
        time.sleep(0.5)
        after = shot(f"emoji-{name}")
        ui.check(f"{name}: Edit > Emoji & Symbols opens the viewer", until(lambda: any("moji" in n for _, n in seen())), differs(before, after, (0, 30, 1440, 800)))
        if name == "terminal":
            ui.key(ui.RETURN)
            row = (430, 280, 640, 302)
            ui.check("and Return puts it into Terminal", until(lambda: differs(before, shot("emoji-terminal-inserted"), row) > 60), differs(before, shot("emoji-terminal-inserted"), row))
        ui.key(ui.ESC)
        ui.key(ui.ESC)
        end_apps()


time.sleep(4)
ui.hold_pointer()
for part in PARTS:
    try:
        globals()["part_" + part]()
    except Exception as e:
        ui.check(f"{part} ran to its end", False, repr(e))
        end_apps()
ui.finish()
