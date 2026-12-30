#!/usr/bin/env python3
"""The steps of music-services.sh, inside its nested session."""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

MODE, F = sys.argv[1], os.environ["MUSIC_FLATPAK"]
assert os.environ["FLATPAK_USER_DIR"].startswith(F) and os.environ["FLATPAK_SYSTEM_DIR"].startswith(F)
CONF = os.environ["XDG_CONFIG_HOME"] + "/shelf/shell.conf"
WHEEL, ROW = 4, (0.94, 0.201)     # notches down to System Settings' Music row, and where its menu is then
KEYS = {"playpause": 164, "next": 163}


def service():
    group = ""
    for line in open(CONF).read().splitlines():
        group = line if line.startswith("[") else group
        if group == "[Music]" and line.startswith("service="):
            return line[8:]
    return ""


def calls(path):
    try:
        return open(f"{F}/{path}").read().splitlines()
    except FileNotFoundError:
        return []


def shot(name):
    ui.capture(f"{MODE}-{name}")


def installed():
    return os.path.exists(F + "/user/app/com.spotify.Client/current/active")


time.sleep(6)
ui.hold_pointer()

# ---- the question
setup = subprocess.Popen(["shelf-setup-assistant", "--page", "music"])
x, y, w, h = ui.window("Setup Assistant", 20)
time.sleep(1.5)
shot("1-question")
left, top = x + (w - 600) / 2 + 20, y + 216
ROWS = [top + 18 + i * 40 for i in range(4)]     # YouTube Music, Spotify, Apple Music, None
ui.click(left, ROWS[1], 1)
shot("2-spotify-asked")
ui.check("Spotify: asked for, nothing installed or chosen yet", service() == "ask" and not installed(), service())
ui.click(x + w / 2 + 237, top + 272, 0.4)
shot("3-installing")
ui.check("Install puts it there and makes it Music", ui.wait_for(lambda: service() == "spotify", 60) and installed(), service())
time.sleep(1)
shot("4-chosen")
setup.terminate()
setup.wait()

# ---- one Music
time.sleep(2)
ui.shell("ShowSpotlight", "spotify")
time.sleep(1.5)
shot("5-spotlight")
ui.shell("CloseAll")
ui.shell("ToggleApps")
time.sleep(1.5)
shot("6-apps")
ui.shell("CloseAll")
time.sleep(0.5)
subprocess.run(["shelf-music"], check=True)
ui.check("shelf-music starts Spotify", ui.window("spotify", 15) is not None and "flatpak run com.spotify.Client" in calls("calls"), calls("calls")[-3:])
time.sleep(2)
shot("7-running")
ui.key(KEYS["playpause"], 0.8)
ui.key(KEYS["next"], 0.8)
got = [c.split()[1] for c in calls("player") if c.startswith("CALL")]
ui.check("the media keys go to Spotify", got[:2] == ["PlayPause", "Next"], got)
starts = len([c for c in calls("calls") if " run " in c])
subprocess.run(["shelf-music"], check=True)
time.sleep(1)
ui.check("opening Music again brings the window forward", len([c for c in calls("calls") if " run " in c]) == starts and ui.active_window().startswith("spotify"), ui.active_window())
for i, name in ((1, "music"), (6, "controls")):
    ui.shell("OpenMenuAt", i)
    time.sleep(0.8)
    shot(f"8-menu-{name}")
    ui.key(ui.ESC, 0.4)
ui.shell("CloseAll")
ui.shell("ToggleControlCenter")
time.sleep(1.2)
shot("9-control-center")
ui.shell("CloseAll")
ui.shell("DockMenu", "org.shelf.music")
time.sleep(0.8)
shot("10-dock-menu")
ui.key(ui.ESC, 0.4)

# ---- System Settings: None
ui.quit_apps("shelf-keycatcher")
settings = subprocess.Popen(["shelf-settings", "--pane", "desktop-dock"])
sx, sy, sw, sh = ui.window("org.shelf.settings", 20)
time.sleep(2)
ui.move(sx + sw * 0.65, sy + sh * 0.6)
ui.pointer("wheel", 15, WHEEL, 60)
time.sleep(1)
shot("11-settings")
ui.click(sx + sw * ROW[0], sy + sh * ROW[1], 1)
shot("12-settings-choices")
for _ in range(4):     # past Apple Music
    ui.key(ui.DOWN, 0.15)
ui.key(ui.RETURN, 1)
ui.check("System Settings: None", ui.wait_for(lambda: service() == "none", 5), service())
settings.terminate()
settings.wait()
time.sleep(1)
ui.shell("ShowSpotlight", "spotify")
time.sleep(1.5)
shot("13-none")
ui.shell("CloseAll")
ui.check("nothing was uninstalled", installed())
ui.finish()
