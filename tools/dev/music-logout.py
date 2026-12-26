#!/usr/bin/env python3
"""Logging out while Music plays, put away in the Dock: KWin closes every window as ksmserver asks it to, and Zen has to end by
itself, quickly, with its profile complete. Then the signal that a session already going sends, and Zen stopped in its tracks.
  UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> MUSIC_SCRIPT=music-logout.py tools/dev/music-real.sh <out> dark"""
import glob
import json
import os
import re
import signal
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

PROFILE = os.environ["MUSIC_TEST"] + "/shelf-music"


def wait(cond, secs):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.1)
    return False


def windows():
    return ui.kwin_js('for (const w of workspace.windowList()) if (w.normalWindow && String(w.resourceClass).includes("zen")) print("W|" + w.caption)').count("W|")


def zens():
    """Music's own processes, by the throwaway profile in their command line."""
    found = []
    for d in glob.glob("/proc/[0-9]*"):
        try:
            args = open(d + "/cmdline", "rb").read().split(b"\0")
        except OSError:
            continue
        if args[0] in (b"/app/zen/zen", b"/app/zen/zen-bin") and PROFILE.encode() in args:
            found.append(int(d[6:]))
    return found


def playing():
    names = subprocess.run(["busctl", "--user", "list", "--no-legend"], capture_output=True, text=True).stdout
    name = re.search(r"org\.mpris\.MediaPlayer2\.\S+", names)
    return bool(name) and "Playing" in subprocess.run(["busctl", "--user", "get-property", name[0], "/org/mpris/MediaPlayer2",
                                                       "org.mpris.MediaPlayer2.Player", "PlaybackStatus"], capture_output=True, text=True).stdout


def cli(*args):
    t = time.time()
    r = subprocess.run(["shelf-music", *args], capture_output=True, text=True, timeout=120)
    return r.returncode, time.time() - t


time.sleep(6)
ui.hold_pointer()
rc, _ = cli()
ui.check("Music plays", rc == 0 and wait(playing, 60))
time.sleep(5)
ui.click(700, 500, 1)    # the page only asks "Leave this page?" after it was used
ui.kwin_js('for (const w of workspace.windowList()) if (String(w.resourceClass).endsWith("shelf.music")) w.minimized = true')
time.sleep(2)
ui.check("put away, still playing", playing())
t = time.time()
ui.kwin_js('for (const w of workspace.windowList()) if (w.normalWindow) w.closeWindow()')
ended = wait(lambda: not zens(), 20)
ui.check("logging out: Zen ends by itself", ended, f"{time.time() - t:.1f} s")
print(f"info ended after {time.time() - t:.1f} s", flush=True)
marks = json.load(open(PROFILE + "/sessionCheckpoints.json"))
ui.check("... having written its profile", marks.get("sessionstore-final-state-write-complete") and marks.get("profile-before-change"), marks)
ui.check("... cookies included", not os.path.exists(PROFILE + "/cookies.sqlite-wal") or not os.path.getsize(PROFILE + "/cookies.sqlite-wal"))
log = open(PROFILE + "/zen.log", errors="replace").read()
print(f"info zen.log: {len(log)} bytes; addresses: {sorted(set(re.findall(r'https?://[^/ ]+', log)))[:20]}", flush=True)
ui.check("no page addresses in the log", "watch?v=" not in log and "list=" not in log, re.findall(r".*watch\?v=.*", log)[:3])

rc, _ = cli()
ui.check("it starts again and plays", rc == 0 and wait(playing, 60))
t = time.time()
for pid in zens():
    os.kill(pid, signal.SIGTERM)
ui.check("a session that is already going: ends on the signal", wait(lambda: not zens(), 10), f"{time.time() - t:.1f} s")
rc, _ = cli()
ui.check("... and starts normally after it", rc == 0 and wait(lambda: windows() == 1, 30), windows())

for pid in zens():
    os.kill(pid, signal.SIGSTOP)
t = time.time()
rc, _ = cli("--quit")
print(f"info --quit of a stopped Zen: {rc} after {time.time() - t:.1f} s", flush=True)
ui.check("a hung Zen doesn't hang the launcher", time.time() - t < 60)
for pid in zens():
    os.kill(pid, signal.SIGCONT)
ui.check("... and it quits when it wakes up", wait(lambda: not zens(), 20))
for i in [d for d in os.listdir(os.environ["XDG_RUNTIME_DIR"] + "/.flatpak") if d.isdigit()]:   # this session's only
    subprocess.run(["flatpak", "kill", i], stderr=subprocess.DEVNULL)
ui.finish()
