#!/usr/bin/env python3
"""Settings > Displays: High Dynamic Range, variable refresh rate and the color profile appear only for a display that can do it, and the clicks reach
kscreen-doctor. A stand-in of that name answers, so no display is ever asked. Run like textedit-e2e.py."""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import a11y  # noqa: E402
import uidrive as ui  # noqa: E402

MODE = sys.argv[1] if len(sys.argv) > 1 else "light"
home = Path(os.environ["HOME"])
assert ".cache" in str(home) or "/tmp" in str(home), "only in the harness's throwaway home"
bin_, state, calls = home / "bin", home / "displays.json", home / "calls"
bin_.mkdir()
fake = bin_ / "kscreen-doctor"
fake.write_text(f'''#!/usr/bin/env python3
import json, sys
state = json.load(open({str(state)!r}))
if sys.argv[1:] == ["-j"]:
    print(json.dumps(state)); sys.exit()
open({str(calls)!r}, "a").write(" ".join(sys.argv[1:]) + "\\n")
for a in sys.argv[1:]:
    _, name, key, value = a.split(".", 3)
    o = next(o for o in state["outputs"] if o["name"] == name)
    if key in ("hdr", "wcg"): o[key] = value == "enable"
    if key == "iccprofile": o["iccProfilePath"] = value
    if key == "colorProfileSource": o[key] = ["sRGB", "ICC", "EDID"].index(value)
    if key == "vrrpolicy": o["vrrPolicy"] = ["never", "always", "automatic"].index(value)
json.dump(state, open({str(state)!r}, "w"))
''')
fake.chmod(0o755)


def output(name, x, priority, **more):
    return {"id": priority, "name": name, "enabled": True, "connected": True, "pos": {"x": x, "y": 0}, "size": {"width": 1920, "height": 1080}, "scale": 1,
            "rotation": 1, "priority": priority, "currentModeId": "1", "preferredModes": ["1"],
            "modes": [{"id": "1", "name": "1920x1080@240", "refreshRate": 240, "size": {"width": 1920, "height": 1080}}], **more}


# the keys are there only when Output::capabilities() has them: checked against libkscreen 6.8.4's ConfigSerializer
state.write_text(json.dumps({"outputs": [output("DP-1", 0, 1), output("DP-2", 1920, 2, vrrPolicy=0, hdr=False, wcg=False, colorProfileSource=0, iccProfilePath="/usr/share/color/Monitor 2.icc", **{"sdr-brightness": 200})]}))
calls.write_text("")
os.environ.update(QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE", QT_FORCE_STDERR_LOGGING="1", PATH=f"{bin_}:{ui.BUILD}/bin:" + os.environ["PATH"])
ui.hold_pointer()
log = Path(f"{ui.OUT}/settings-{MODE}.log")
app = subprocess.Popen(["shelf-settings", "--pane", "displays"], stdout=log.open("w"), stderr=subprocess.STDOUT)
g = ui.window("org.shelf.settings", 20)
time.sleep(2.5)
now = lambda: next(o for o in json.loads(state.read_text())["outputs"] if o["name"] == "DP-2")  # noqa: E731


def rows():
    return [t for t in a11y.walk(a11y.app("shelf-settings")) if "High Dynamic Range" in t[2] or "Variable refresh rate" in t[2]]


def press(name, role=None):
    box = next((t[4] for t in a11y.walk(a11y.app("shelf-settings")) if name in t[2] and (t[1] != "label" if role is None else t[1] == role) and t[4][2] > 0), None)
    ui.check(f"there is {name!r}", box is not None)
    if box:
        ui.click(g[0] + box[0] + box[2] / 2, g[1] + box[1] + box[3] / 2, 1)


ui.check("an ordinary display: neither row", not rows(), [t[1:3] for t in rows()])
ui.capture(f"displays-plain-{MODE}")
# the second display in the arrangement: its middle is one display to the right of the middle of the two
ui.click(g[0] + g[2] - (g[2] - 226) / 2 + 60, g[1] + 130, 1)
ui.capture(f"displays-hdr-{MODE}")
ui.check("one that can: both rows", {n for n in ("High Dynamic Range", "Variable refresh rate") if any(n in t[2] for t in rows())} == {"High Dynamic Range", "Variable refresh rate"},
         [t[1:3] for t in rows()])
ui.check("looking changes nothing", calls.read_text() == "")
press("Color profile")
ui.capture(f"displays-profile-{MODE}")
ui.type_text("monitor")
ui.key(ui.RETURN, 1.5)
ui.check("color profile: the file", now()["colorProfileSource"] == 1 and now()["iccProfilePath"] == "/usr/share/color/Monitor 2.icc", calls.read_text())
press("High Dynamic Range", "check box")
ui.check("HDR on, with the wide colours", now()["hdr"] and now()["wcg"], calls.read_text())
ui.capture(f"displays-hdr-on-{MODE}")
press("Variable refresh rate")
ui.capture(f"displays-vrr-menu-{MODE}")
ui.key(103)          # Up, Up: from the end to Always
ui.key(103)
ui.key(ui.RETURN, 1.5)
ui.check("variable refresh rate: Always", now()["vrrPolicy"] == 1, calls.read_text())
press("High Dynamic Range", "check box")
ui.check("HDR off again", not now()["hdr"] and not now()["wcg"])
ui.check("the other display was left alone", "DP-1.colorProfileSource" not in calls.read_text() and "DP-1.hdr" not in calls.read_text() and "DP-1.vrr" not in calls.read_text(), calls.read_text())
ui.capture(f"displays-end-{MODE}")
app.terminate()
app.wait()
ui.check("no QML errors", not any(w in log.read_text() for w in ("TypeError", "ReferenceError", "Unable to assign")), log.read_text()[-400:])
ui.finish()
