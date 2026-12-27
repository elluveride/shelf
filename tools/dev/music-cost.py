#!/usr/bin/env python3
"""Runs inside tools/dev/music-real.sh with MUSIC_SCRIPT=music-cost.py MUSIC_BRIDGE=<free port>: what Music costs while a song plays.
CPU of all of Zen's processes (100 = one core), of KWin and of the shell, and the times between Zen's frames, for: the full player
with and without the drifting colours, the pane, the page, covered by another window, minimized, closed, closed with the MiniPlayer.
  MUSIC_URL=<song>    a video (default) or a song with a cover only
  MUSIC_HZ=240        the nested display's rate (60 without it)
  MUSIC_SECS=12       length of each measurement; every case is measured twice, in turns
The nested display isn't the real one: numbers compare the cases with each other, on the same busy or idle PC (load is printed)."""
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import uidrive as ui  # noqa: E402

sys.argv = [sys.argv[0], sys.argv[1]]
src = open(f"{HERE}/music-real.py", encoding="utf-8").read()
exec(compile(src[:src.index("\ntime.sleep(6)\n")], "music-real.py", "exec"))   # its helpers only
from music_probe import Bridge  # noqa: E402

SECS, HZ = float(os.environ.get("MUSIC_SECS", "12")), int(os.environ.get("MUSIC_HZ", "60"))
CLOSED_LIMIT = float(os.environ.get("MUSIC_CLOSED_LIMIT", "0"))      # how much CPU a window nobody sees may use; 0: only told
TICK = os.sysconf("SC_CLK_TCK")
WIN = 'for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music") && w.caption == "Music") '


def processes():
    """pid -> (parent, arguments)"""
    out = {}
    for d in os.listdir("/proc"):
        if d.isdigit():
            try:
                stat = open(f"/proc/{d}/stat").read()
                args = open(f"/proc/{d}/cmdline", "rb").read().replace(b"\0", b" ").decode(errors="replace").strip()
                out[int(d)] = (int(stat.rsplit(")", 1)[1].split()[1]), args)
            except OSError:
                pass
    return out


def zen():
    """Zen's own processes: name -> pids."""
    every, found = processes(), {}
    main = [p for p, (_, a) in every.items() if a.startswith("/app/zen/zen") and PROFILE in a and "-contentproc" not in a]
    todo = [(p, "main") for p in main]
    while todo:
        pid, name = todo.pop()
        found.setdefault(name, []).append(pid)
        for c, (parent, a) in every.items():
            if parent == pid:
                words = a.split()
                todo.append((c, words[-1] if words and "-contentproc" in a else "helper"))
    return found


def used(pid):
    try:
        f = open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()
        return (int(f[11]) + int(f[12])) / TICK
    except OSError:
        return 0


def others():
    bus = {"kwin": "org.kde.KWin", "shell": "org.shelf.Shell"}
    out = {}
    for k, name in bus.items():
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.freedesktop.DBus", "/", "org.freedesktop.DBus", "GetConnectionUnixProcessID", "s", name],
                           capture_output=True, text=True).stdout
        if r:
            out[k] = [json.loads(r)["data"][0]]
    return out


FRAMES = """const w = Services.wm.getMostRecentWindow("navigator:browser"), u = w.windowUtils, all = [], end = Date.now() + %d;
while (Date.now() < end) { const h = u.startFrameTimeRecording(); await new Promise(r => w.setTimeout(r, 4000)); all.push(...(u.stopFrameTimeRecording(h) || [])); }
const f = all.sort((a, b) => a - b); return f.length ? [f.length, f[f.length >> 1], f[Math.floor(f.length * .95)], f[Math.floor(f.length * .99)], f[f.length - 1]] : [0]"""


def frames():
    """Apart from the CPU, because recording and asking cost something themselves."""
    return page.ask(FRAMES % 7900, where="")


def cost():
    groups = {**zen(), **others()}
    a, t = {k: sum(map(used, p)) for k, p in groups.items()}, time.monotonic()
    time.sleep(SECS)
    took = time.monotonic() - t
    r = {k: 100 * (sum(map(used, p)) - a[k]) / took for k, p in groups.items()}
    shell = {k: r.pop(k) for k in ("kwin", "shell") if k in r}
    return {"zen": sum(r.values()), **shell, "parts": {k: round(v, 1) for k, v in sorted(r.items(), key=lambda x: -x[1]) if v >= 0.3}}


def style(css):
    page.ask("let s = document.querySelector('#shelf-test-style') || document.head.appendChild(Object.assign(document.createElement('style'), { id: 'shelf-test-style' })); s.textContent = " + json.dumps(css))


def full(want):
    if bridge.send("state")["fullPlayer"] is not want:
        bridge.send("full-player")
        time.sleep(1.5)


def lyrics_on(want):
    if bridge.send("state")["lyrics"] is not want:
        bridge.send("lyrics")
        time.sleep(1.5)


def case_full(drift=True):
    full(True)
    lyrics_on(True)
    style("" if drift else "ytmusic-app-layout::before { animation: none !important; }")


def case_page():
    full(False)
    lyrics_on(False)


def case_pane():
    full(False)
    lyrics_on(True)


def light(n):
    m = json.loads(ui.kwin_js(WIN + "{ const g = w.frameGeometry; print(JSON.stringify([g.x, g.y])) }"))
    ui.click(m[0] + 26 + 23 * n, m[1] + 26, 2)


def front():
    cli()
    wait(lambda: ui.kwin_js(WIN + "print(w.minimized)").strip() == "false", 10)
    time.sleep(1.5)


COVER = """import QtQuick
import QtQuick.Window
Window { visible: true; width: 1440; height: 860; title: "cover"; color: "#ffffff" }
"""
results = {}


def measure(name, look=True):
    time.sleep(3)
    if page.ask("return !!document.querySelector('.ad-showing')"):
        adverts_over()
        time.sleep(3)
    f = frames() if look else None
    c = cost()
    seen = page.ask("return [document.visibilityState, document.querySelector('ytmusic-player video').paused, document.getAnimations().filter(a => a.playState == 'running').map(a => a.animationName || a.transitionProperty || 'script').slice(0, 9)]")
    results.setdefault(name, []).append({**c, "frames": f, "page": seen})
    print(f"info {name:32} zen {c['zen']:6.1f} %  kwin {c.get('kwin', 0):5.1f} %  shell {c.get('shell', 0):5.1f} %  frames in 8 s, ms median/95/99/longest: "
          f"{' '.join(f'{x:.4g}' for x in f) if f else '-'}  {c['parts']} {seen} load {os.getloadavg()[0]:.1f}", flush=True)


time.sleep(6)
ui.hold_pointer()
if HZ != 60:
    subprocess.run(["sh", "-c", f"kscreen-doctor output.1.addCustomMode.1440.900.{HZ * 1000}.reduced; sleep 1; kscreen-doctor output.1.mode.2"], stdout=subprocess.DEVNULL)
    time.sleep(2)
print("info display", ui.kwin_js("const o = workspace.activeScreen; print(o.geometry.width + ' x ' + o.geometry.height)").strip(), "asked for", HZ, "Hz", flush=True)
cli()
ui.check("the window is there", wait(lambda: len(windows()) == 1, 60), windows())
page = Probe(PROFILE)


def there():
    try:
        return page.ask("return document.documentElement.hasAttribute('shelf-page') && !!document.querySelector('ytmusic-player video')?.duration")
    except (RuntimeError, TimeoutError):
        return False


ui.check("page.js is at work and a song is there", wait(there, 90))
bridge = Bridge(os.environ["MUSIC_BRIDGE"])
main_window(100, 40, 1200, 760)
ui.check("the adverts end", adverts_over())
bridge.send("repeat")
time.sleep(1.5)
bridge.send("repeat")      # one song, again and again: nothing else comes in between
time.sleep(5)
ui.move(1437, 897, 0.5)
qml = os.environ["XDG_RUNTIME_DIR"] + "/cover.qml"
open(qml, "w").write(COVER)

for turn in range(int(os.environ.get("MUSIC_TURNS", "2"))):
    main_window(100, 40, 1200, 760)
    case_full()
    measure("full player, drifting")
    case_full(False)
    measure("full player, still")
    style("")
    case_pane()
    measure("lyrics pane")
    case_page()
    measure("page")
    case_full()
    window = subprocess.Popen(["/usr/lib/qt6/bin/qml", qml], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ui.check("another window covers it", wait(lambda: "cover" in ui.kwin_js("for (const w of workspace.windowList()) print(w.caption)"), 10))
    ui.kwin_js('for (const w of workspace.windowList()) if (w.caption == "cover") { w.frameGeometry = { x: 0, y: 30, width: 1440, height: 860 }; workspace.activeWindow = w }')
    time.sleep(1)
    if turn == 0:
        ui.capture(f"cost-{MODE}-covered")
    measure("full player, covered")
    window.terminate()
    window.wait()
    front()
    light(1)
    measure("minimized (full player)", False)
    front()
    light(0)
    measure("closed (full player)", False)
    front()
    ui.pointer("keydown", 29, "keydown", 56, "key", 50, "keyup", 56, "keyup", 29)     # Opt+Cmd+M
    time.sleep(2)
    if turn == 0:
        ui.capture(f"cost-{MODE}-mini")
    measure("MiniPlayer (window closed)", False)
    front()
    case_page()
    light(0)
    measure("closed (page)", False)
    front()

page.ask("document.querySelector('ytmusic-player video').pause()")
light(0)
measure("closed, paused", False)
print("COST " + json.dumps(results), flush=True)
best = {k: min(x["zen"] for x in v) for k, v in results.items()}
if CLOSED_LIMIT:
    for k in ("full player, covered", "minimized (full player)", "closed (full player)", "MiniPlayer (window closed)", "closed (page)"):
        ui.check(f"{k}: Zen stays below {CLOSED_LIMIT} % of a core", best[k] <= CLOSED_LIMIT, best[k])
        ui.check(f"{k}: nothing on the page moves", not results[k][-1]["page"][2], results[k][-1]["page"][2])
front()
cli("--quit")
wait(lambda: not windows(), 15)
ui.finish()
