#!/usr/bin/env python3
"""Screen recordings with sound, by real clicks in the Cmd+Shift+5 toolbar: neither, Computer Audio, Microphone, both. The sound server is a
private one without any hardware (quiet-sound.sh): the "computer" plays 440 Hz into a sink nobody hears, the "microphone" is a made-up
source with 1000 Hz. What is in the file is measured. Run like screenshot-e2e.py.
RECORD_CASES=computer,computer,none,microphone,both: these, in this order."""
import json
import math
import os
import struct
import subprocess
import sys
import time
import wave
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import uidrive as ui  # noqa: E402

RUN = os.environ["XDG_RUNTIME_DIR"]
assert not RUN.startswith("/run/user"), "only in the harness"
subprocess.run(["bash", "-c", f". '{HERE}/quiet-sound.sh'"], check=True)
pactl = lambda *a: subprocess.run(["pactl", *a], check=True, capture_output=True, text=True).stdout
pactl("load-module", "module-null-sink", "sink_name=micfeed")
pactl("load-module", "module-remap-source", "master=micfeed.monitor", "source_name=testmic")
pactl("set-default-source", "testmic")
pactl("set-default-sink", "silent")
time.sleep(1)
names = [l.split("\t")[1] for kind in ("sinks", "sources") for l in pactl("list", "short", kind).splitlines()]
ui.check("only made-up devices", sorted(names) == ["micfeed", "micfeed.monitor", "silent", "silent.monitor", "testmic"], names)
if set(names) - {"micfeed", "micfeed.monitor", "silent", "silent.monitor", "testmic"}:
    ui.finish()
players = []
for sink, hz in (("silent", 440), ("micfeed", 1000)):
    with wave.open(f"{RUN}/{hz}.wav", "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
        w.writeframes(b"".join(struct.pack("<hh", *[int(8000 * math.sin(i * 2 * math.pi * hz / 48000))] * 2) for i in range(48000 * 150)))
    players.append(subprocess.Popen(["paplay", f"--device={sink}", f"{RUN}/{hz}.wav"]))

subprocess.run(["bash", str(HERE / "uitree/build.sh"), f"{ui.BUILD}/uitree"], check=True, stdout=subprocess.DEVNULL)
ENV = os.environ | {"QT_QPA_GENERIC_PLUGINS": "uitree", "QT_PLUGIN_PATH": f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", "")}


def item(name):
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree.shelf_screenshot", "/UiTree", "org.shelf.UiTree", "Dump"], capture_output=True, text=True)
    tree = json.loads(json.loads(r.stdout)["data"][0]) if r.returncode == 0 else []
    return next((c for w in tree for c in w["controls"] if c["object"] == name), None)


def click(name, settle=0.7):
    ui.wait_for(lambda: item(name), 10)
    c = item(name)
    ui.click(c["x"] + c["width"] / 2, c["y"] + c["height"] / 2, settle)


def tones(file):
    """level of 440 Hz and 1000 Hz in the file, None without a sound track; seconds of sound and of picture"""
    probe = json.loads(subprocess.run(["ffprobe", "-v", "error", "-show_streams", "-of", "json", file], capture_output=True, text=True).stdout)
    if not any(s["codec_type"] == "audio" for s in probe["streams"]):
        return None, None, 0, 0
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", file, "-map", "0:a:0", "-ac", "1", "-ar", "8000", "-f", "f32le", "-"], capture_output=True).stdout
    a = np.frombuffer(raw, np.float32)
    f = np.abs(np.fft.rfft(a * np.hanning(len(a)))) / max(1, len(a)) * 4
    at = lambda hz: float(f[int((hz - 5) * len(a) / 8000):int((hz + 5) * len(a) / 8000) + 1].max()) if len(a) > 800 else 0.0
    frames = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "packet=pts_time", "-of", "csv=p=0", file], capture_output=True, text=True).stdout.split()
    t = [float(v.strip(",")) for v in frames if v.strip(",") not in ("", "N/A")]
    return at(440), at(1000), len(a) / 8000, (max(t) - min(t)) if t else 0


ui.hold_pointer()
time.sleep(2)
desktop = Path(subprocess.run(["xdg-user-dir", "DESKTOP"], capture_output=True, text=True).stdout.strip())
assert ".cache" in str(desktop), "only in the harness's throwaway home"
CASES = {"none": (False, False), "computer": (True, False), "microphone": (False, True), "both": (True, True)}
for computer, microphone in (CASES[c] for c in os.environ.get("RECORD_CASES", "none,computer,microphone,both").split(",")):
    what = " and ".join(n for n, on in (("Computer Audio", computer), ("Microphone", microphone)) if on) or "no sound"
    before = set(desktop.glob("Screen Recording*"))
    log = open(f"{ui.OUT}/recording.log", "a")
    p = subprocess.Popen(["shelf-screenshot"], env=ENV, stderr=log)
    click("recordScreen")
    for name, on in (("menuSystemAudio", computer), ("menuMicrophone", microphone)):
        if on:
            click("optionsButton")
            click(name)
    click("captureButton", 1)
    began = ui.wait_for(lambda: subprocess.run(["busctl", "--user", "status", "org.shelf.Recorder"], capture_output=True).returncode == 0, 12)
    for i in range(20):   # something for the picture to change
        ui.move(300 + 20 * i, 400, 0.2)
    subprocess.run(["busctl", "--user", "call", "org.shelf.Recorder", "/Recorder", "org.shelf.Recorder", "Stop"], capture_output=True)
    stopped = time.time()
    ui.wait_for(lambda: set(desktop.glob("Screen Recording*")) - before, 12)
    took = time.time() - stopped
    new = sorted(set(desktop.glob("Screen Recording*")) - before)
    if p.poll() is None:
        p.terminate()
    p.wait(8)
    if not new:
        ui.check(f"{what}: a file", False, open(log.name).read()[-300:])
        continue
    c, m, sound, picture = tones(str(new[0]))
    shown = f"440 Hz {c}, 1000 Hz {m}, sound {sound:.1f} s, picture {picture:.1f} s, saved after {took:.1f} s, {new[0].name}"
    print("info", what + ":", shown)
    if not computer and not microphone:
        ui.check("no sound: no sound track", c is None, shown)
        continue
    ui.check(f"{what}: what the computer plays is {'' if computer else 'not '}in it", c is not None and (c > 0.02) == computer, shown)
    ui.check(f"{what}: what the microphone hears is {'' if microphone else 'not '}in it", m is not None and (m > 0.02) == microphone, shown)
    ui.check(f"{what}: as long as the picture", abs(sound - picture) < 0.7, shown)
for p in players:
    p.terminate()
ui.finish()
