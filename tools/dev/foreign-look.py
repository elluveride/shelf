#!/usr/bin/env python3
"""Shelf's look on windows other toolkits draw: traffic lights, corners and shadow of GTK 4, libadwaita, Electron and VS Code, with
"Use Shelf's colors in other apps" off and on. None of them has to be installed; name where they lie (a part without its variable is left out):
  FOREIGN_GTK4=<folder with the unpacked packages gtk4, libadwaita and what they miss: usr/lib, usr/share>
  FOREIGN_ELECTRON=<an electron program>   FOREIGN_CODE=<VS Code's own `code` program, e.g. inside its Flatpak>
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir>
  SHOT_APP_CMD='. tools/dev/quiet-portal.sh; python3 tools/dev/foreign-look.py dark; kill $QUIET_PORTAL_PIDS' SHOT_APP_WAIT=300 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-foreign
Everything runs in the harness's throwaway home, VS Code and Electron without network."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

os.environ["GSETTINGS_BACKEND"] = "keyfile"      # in the throwaway home
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402
from PIL import Image  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "dark"
ONLY = sys.argv[2:]
home = Path(os.environ["HOME"])
assert ".cache" in str(home), "only in the harness's throwaway home"
PREFIX = Path(os.environ["XDG_RUNTIME_DIR"]).parent / "prefix"
os.environ["PATH"] = f"{PREFIX}/bin:" + os.environ["PATH"]
GTK4, ELECTRON, CODE = (os.environ.get("FOREIGN_" + n, "") for n in ("GTK4", "ELECTRON", "CODE"))
AT = (300, 150)      # where the window is put: over the plain backdrop

GTK_APP = """
import sys, gi
gi.require_version('Gtk', '4.0'); gi.require_version('Adw', '1')
from gi.repository import Gtk, Adw, GLib
kind = sys.argv[1]
GLib.set_prgname('gtk4.' + kind)
def go(app):
    if kind == 'adw':
        w = Adw.ApplicationWindow(application=app, default_width=620, default_height=420, title='libadwaita')
        v = Adw.ToolbarView(); h = Adw.HeaderBar(); h.pack_end(Gtk.Button(icon_name='open-menu-symbolic')); v.add_top_bar(h)
        box = Gtk.Box(orientation=1, spacing=12, margin_top=24, margin_start=24, margin_end=24)
        g = Adw.PreferencesGroup(title='Group'); g.add(Adw.SwitchRow(title='A switch', active=True)); g.add(Adw.ActionRow(title='A row', subtitle='with a line under it'))
        b = Gtk.Button(label='Default'); b.add_css_class('suggested-action'); box.append(g); box.append(b); v.set_content(box); w.set_content(v)
    else:
        w = Gtk.ApplicationWindow(application=app, default_width=620, default_height=420, title='GTK 4 ' + kind)
        if kind == 'bar':
            h = Gtk.HeaderBar(); h.pack_end(Gtk.Button(label='Button')); w.set_titlebar(h)
        w.set_child(Gtk.Label(label='text'))
    w.present()
    print('layout', Gtk.Settings.get_default().props.gtk_decoration_layout, flush=True)
app = (Adw if kind == 'adw' else Gtk).Application(application_id='gtk4.' + kind, flags=32)
app.connect('activate', go)
app.run([])
"""

ELECTRON_APP = """
const { app, BrowserWindow, nativeTheme } = require('electron')
const kind = process.env.KIND
app.setName('electron-' + kind)
app.setDesktopName('electron.' + kind + '.desktop')
app.whenReady().then(() => {
  const dark = nativeTheme.shouldUseDarkColors
  const o = { width: 760, height: 460, title: 'Electron ' + kind, backgroundColor: dark ? '#1f1f1f' : '#ffffff' }
  if (kind === 'overlay') Object.assign(o, { titleBarStyle: 'hidden', titleBarOverlay: { color: dark ? '#181818' : '#f3f3f3', symbolColor: dark ? '#cccccc' : '#333333', height: 35 } })
  if (kind === 'none') o.frame = false
  const w = new BrowserWindow(o)
  w.loadURL('data:text/html,<meta name=color-scheme content="light dark"><title>Electron ' + kind + '</title><body style="margin:0;font:13px sans-serif">' +
    '<div style="position:fixed;top:0;left:env(titlebar-area-x,0);width:env(titlebar-area-width,100%25);height:35px;background:' + (dark ? '%23181818' : '%23f3f3f3') +
    ';app-region:drag;text-align:center;line-height:35px">bar of the app</div><p style="margin:60px 20px">text')
})
"""


def start(kind, on):
    log = open(f"{ui.OUT}/{MODE}-{kind}-{on}.log", "w")
    if kind.startswith("gtk4"):
        (home / "gtk4.py").write_text(GTK_APP)
        env = {"LD_LIBRARY_PATH": f"{GTK4}/usr/lib", "GI_TYPELIB_PATH": f"{GTK4}/usr/lib/girepository-1.0", "GDK_BACKEND": "wayland",
               "XDG_DATA_DIRS": f"{GTK4}/usr/share:" + os.environ.get("XDG_DATA_DIRS", "/usr/share"), "GSETTINGS_SCHEMA_DIR": f"{GTK4}/usr/share/glib-2.0/schemas"}
        cmd, match = ["python3", str(home / "gtk4.py"), kind[5:]], "gtk4." + kind[5:]
    else:
        flags = ["--ozone-platform=wayland", "--no-sandbox", "--disable-gpu", f"--user-data-dir={home}/{kind}-{on}"]
        env, cmd = {}, ["bwrap", "--dev-bind", "/", "/", "--unshare-net", "--die-with-parent"]
        if kind == "code":
            cmd, match = [*cmd, CODE, *flags, f"--extensions-dir={home}/code-ext", "--disable-telemetry", "--disable-updates", "--skip-welcome", "--disable-workspace-trust", "--password-store=basic", "--new-window"], "Visual Studio Code"
        else:
            d = home / "electron-app"
            d.mkdir(exist_ok=True)
            (d / "package.json").write_text('{"name": "shelf-electron-standin", "version": "1.0.0", "main": "main.js"}')
            (d / "main.js").write_text(ELECTRON_APP)
            env, match = {"KIND": kind[9:]}, "Electron " + kind[9:]
            cmd = [*cmd, ELECTRON, *flags, str(d)]
    return subprocess.Popen(cmd, env=os.environ | env, stdout=log, stderr=log), match


def lights(im):
    """{name: (x, y, width, height)} of the round lights in the window's top bar, from its corner"""
    want = {"close": lambda r, g, b: r > 200 and g < 165 and b < 165, "minimize": lambda r, g, b: r > 215 and 150 < g < 225 and b < 110, "zoom": lambda r, g, b: g > 160 and r < 170 and b < 140}
    out = {}
    for name, is_ in want.items():
        hits = [(x, y) for x in range(im.width) for y in range(min(60, im.height)) if is_(*im.getpixel((x, y))) and (x < 120 or x > im.width - 150)]
        if len(hits) > 50:
            xs, ys = [h[0] for h in hits], [h[1] for h in hits]
            out[name] = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, max(xs) - min(xs) + 1, max(ys) - min(ys) + 1)
    return out


def look(kind, on):
    p, match = start(kind, on)
    if not ui.window(match, 40):
        ui.check(f"{kind}: a window", False, open(f"{ui.OUT}/{MODE}-{kind}-{on}.log").read()[-600:])
        p.kill()
        return
    time.sleep(8 if kind == "code" else 3)
    info = ui.kwin_js("for (const w of workspace.windowList()) if (!w.deleted && w.normalWindow && (w.resourceClass + ' ' + w.caption).includes(%s)) { const g = w.frameGeometry;"
                      " w.frameGeometry = {x: %d, y: %d, width: g.width, height: g.height}; workspace.activeWindow = w; print(JSON.stringify({cls: w.resourceClass, noBorder: w.noBorder,"
                      " frame: [w.frameGeometry.x, w.frameGeometry.y, w.frameGeometry.width, w.frameGeometry.height], client: [w.clientGeometry.x, w.clientGeometry.y, w.clientGeometry.width, w.clientGeometry.height],"
                      " buffer: [w.bufferGeometry.x, w.bufferGeometry.y, w.bufferGeometry.width, w.bufferGeometry.height]})) }" % (json.dumps(match), *AT))
    print(f"     {kind} {on}: {info.splitlines()[-1] if info else '?'}", flush=True)
    time.sleep(1.5)
    x, y, w, h = map(round, ui.window(match))
    path = ui.capture(f"{MODE}-{kind}-{on}")
    im = Image.open(path).convert("RGB")
    im.crop((max(0, x - 50), max(0, y - 50), x + w + 50, y + h + 50)).save(path)
    found = lights(im.crop((x, y, x + w, y + h)))
    if kind.startswith("gtk4") and (on == "on" or kind == "gtk4-plain") or kind == "electron-native":
        mid = 15.5 if kind in ("gtk4-plain", "electron-native") else None      # KWin's title bar, or in the middle of the app's
        ok = set(found) == {"close", "minimize", "zoom"} and all(v[0] < 90 and v[3] == 14 and v[1] == (mid or found["zoom"][1]) for v in found.values())
        ui.check(f"{kind}, {on}: round lights at the left", ok and found["zoom"][0] - found["minimize"][0] == 23, found)
    else:
        print(f"     {kind}, {on}: buttons of its own", flush=True)
    if y + h + 80 < im.height:
        near, far = (sum(sum(im.getpixel((x + w // 2 + i, y + h + d))) for i in range(-20, 20)) / 120 for d in (6, 78))
        ui.check(f"{kind}, {on}: a shadow under it", near < far - 5, (near, far))
        corner, outside, inside = (im.getpixel(p) for p in ((x + 1, y + h - 2), (x - 1, y + h - 2), (x + w // 2, y + h - 3)))
        off = lambda a, b: sum(abs(i - j) for i, j in zip(a, b))  # noqa: E731
        ui.check(f"{kind}, {on}: round corners", off(corner, outside) < off(corner, inside), (corner, outside, inside))
    p.terminate()
    try:
        p.wait(6)
    except subprocess.TimeoutExpired:
        p.kill()
    time.sleep(1)


KINDS = (["gtk4-plain", "gtk4-bar", "gtk4-adw"] if GTK4 else []) + (["electron-native", "electron-overlay", "electron-none"] if ELECTRON else []) + (["code"] if CODE else [])
time.sleep(3)
ui.hold_pointer()
for on in ("off", "on"):
    subprocess.run(["shelf-app-theme", "enable" if on == "on" else "disable"], check=True)
    for kind in ONLY or KINDS:
        look(kind, on)
subprocess.run(["shelf-app-theme", "disable"], check=True)
ui.finish()
