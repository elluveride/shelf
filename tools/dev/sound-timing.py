#!/usr/bin/env python3
"""When do interface sounds start, against the picture they belong to (IDEA2.0 12.2: within one frame)? Nobody hears anything: the
nested session has a sound server of its own whose only output goes nowhere (quiet-sound.sh).
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>
  SHELL_WRAP="bash tools/dev/sound-wrap.sh" SHOT_DESKTOP=1 SHOT_APP_WAIT=300 SHOT_APP_EXITS=1 \\
  SHOT_APP_CMD='python3 tools/dev/sound-timing.py' tools/dev/kwin-shot.sh build OUT dark-run-soundtime
Picture: the shell hands the first frame of that window over (framewatch); KWin shows it at its next refresh, so up to one frame
later. Sound: its first sample at the output (soundwatch), known to one cycle of the sound graph (printed). Both on CLOCK_MONOTONIC.
What loudspeakers and screen add on the real computer isn't in it.
SOUND_RUNS=12 per sound, SOUND_IDLE=<s> of silence before each (6: the sound server has gone to sleep by then)."""
import os
import statistics
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

RUN, RUNS, IDLE = os.environ["XDG_RUNTIME_DIR"], int(os.environ.get("SOUND_RUNS", 12)), float(os.environ.get("SOUND_IDLE", 2.5))
FRAME = 1000 / 60
onsets = []
ui.wait_for(lambda: os.path.exists(RUN + "/frames"), 120)   # sound-wrap.sh builds the watchers first
ear = subprocess.Popen([RUN + "/watch/soundwatch"], stdout=subprocess.PIPE, text=True)
ready = threading.Event()


def listen():
    for line in ear.stdout:
        if line.startswith("ready"):
            ready.set()
        else:
            at, cycle = line.split()
            onsets.append((int(at), int(cycle) / 48))


threading.Thread(target=listen, daemon=True).start()
ui.check("the silent output is being listened to", ready.wait(20))


def frames(title, since):
    return [int(x.split(" ", 1)[0]) for x in open(RUN + "/frames") if x.rstrip("\n").endswith(" " + title) and int(x.split(" ", 1)[0]) > since]


def notify():
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications", "--method",
                    "org.freedesktop.Notifications.Notify", "Test", "0", "", "Title", "Text", "[]", "{}", "900"], check=True, stdout=subprocess.DEVNULL)


KINDS = {"volume feedback, HUD": ("shelf-hud", lambda: ui.shell("ShowHud", "volume", "0.4")),
         "alert, banner": (os.environ.get("SOUND_BANNER", "shelf-banner"), notify),
         "screenshot, thumbnail": ("shelf-screenshot-thumb", lambda: ui.shell("Screenshot", 3))}
time.sleep(4)
for name, (title, do) in KINDS.items():
    diffs, cycle, missing = [], 0, 0
    for _ in range(RUNS):
        time.sleep(IDLE)
        before, t = len(onsets), time.monotonic_ns()
        do()
        end = time.time() + 4
        while time.time() < end and not (len(onsets) > before and frames(title, t)):
            time.sleep(0.05)
        f = frames(title, t)
        if len(onsets) == before or not f:
            missing += 1
            continue
        diffs.append((onsets[before][0] - f[0]) / 1e6)
        cycle = max(cycle, onsets[before][1])
        time.sleep(1.8)   # the HUD, the banner go
    if not diffs:
        ui.check(f"{name}: heard and seen", False, f"{missing} without a sound or a picture; windows: {sorted({x.split(' ', 1)[1].strip() for x in open(RUN + '/frames')})}")
        continue
    d = sorted(diffs)
    print(f"info {name:24} sound after the picture, ms: median {statistics.median(d):6.1f}, {d[0]:.1f} to {d[-1]:.1f} ({len(d)} times, {missing} missed; known to {cycle:.1f} ms sound, {FRAME:.1f} ms picture)", flush=True)
    ui.check(f"{name}: heard and seen every time", missing == 0, missing)
    ui.check(f"{name}: within one frame, as exactly as it can be known", abs(statistics.median(d)) <= FRAME + cycle, round(statistics.median(d), 1))
ear.kill()
ui.finish()
