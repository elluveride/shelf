#!/usr/bin/env python3
"""Settings > Sound, without a sound: a stand-in pw-play in front of PATH writes down what would be played, how loud and where.
  tools/dev/sound-settings.py stand-in DIR      makes DIR/pw-play and DIR/wpctl; their log is DIR/log
  SHOT_SOUNDS=1 PATH=DIR:$PATH SOUND_LOG=DIR/log SHOT_SHELLCONF='[Sound]\\nstartupSound=true\\nalertVolume=0.4' \\
    SHOT_APP_CMD='python3 tools/dev/sound-settings.py' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT dark-run-sound"""
import os
import subprocess
import sys
import time

if sys.argv[1:2] == ["stand-in"]:
    d = os.path.abspath(sys.argv[2])
    os.makedirs(d, exist_ok=True)
    for name, answer in (("pw-play", ""), ("paplay", ""), ("wpctl", 'case "$1" in get-volume) echo "Volume: 0.50";; esac')):
        with open(f"{d}/{name}", "w") as f:
            f.write(f'#!/bin/sh\necho "{name} $*" >> "{d}/log"\n{answer}\n')
        os.chmod(f"{d}/{name}", 0o755)
    open(f"{d}/log", "w").close()
    sys.exit()

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

LOG, CONF = os.environ["SOUND_LOG"], os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
assert os.path.dirname(LOG) == os.environ["PATH"].split(":")[0], "the stand-ins have to come first in PATH"


def heard(do):
    before = len(open(LOG).read().splitlines())
    do()
    time.sleep(1.2)
    return [x for x in open(LOG).read().splitlines()[before:] if x.startswith(("pw-play", "paplay"))]


def settings(**keys):
    with open(CONF, "w") as f:
        f.write("[Sound]\n" + "".join(f"{k}={v}\n" for k, v in keys.items()))
    time.sleep(1)


def notify():
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.Notifications", "--object-path", "/org/freedesktop/Notifications", "--method",
                    "org.freedesktop.Notifications.Notify", "Test", "0", "", "Title", "Text", "[]", "{}", "0"], check=True, stdout=subprocess.DEVNULL)


def volume():
    ui.shell("ShowHud", "volume", "0.4")


start = [x for x in open(LOG).read().splitlines() if "shelf-login" in x]
ui.check("start-up sound, when it is on", len(start) == 1, start)
out = heard(notify)
ui.check("an alert plays at the alert volume", len(out) == 1 and "--volume=0.40" in out[0], out)
ui.check("the output volume is left alone", "set-volume" not in open(LOG).read())
settings(alertVolume=0.4)
out = heard(volume)
ui.check("feedback plays at the output volume", len(out) == 1 and "volume-tick" in out[0] and "--volume=1.00" in out[0], out)
settings(volumeFeedback="false")
ui.check("and not when it is off", heard(volume) == [])
settings(uiSounds="false", effectsDevice="other_sink")
out = heard(notify)
ui.check("alerts don't depend on interface sounds, and go to the chosen device", len(out) == 1 and "--target=other_sink" in out[0], out)
out = heard(lambda: ui.shell("Screenshot", 3))
ui.check("interface sounds are silent when off", out == [], out)
settings(uiSounds="true")
out = heard(lambda: ui.shell("Screenshot", 3))
ui.check("and play when on", len(out) == 1 and "screenshot" in out[0], out)
settings(alertVolume=0)
ui.check("alert volume 0 is silent", heard(notify) == [])
ui.finish()
