#!/usr/bin/env python3
"""Pictures of the glass over a backdrop with detail, to judge the edge lens: an empty desktop shows none. In the nested KWin:
  UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=OUT LENS_PICTURE=/path.jpg SHOT_KWINRC='[Effect-shelf-glass]\\nQuality=full\\nLensBand=20' \\
      SHOT_APP_CMD='python3 tools/dev/lens-shot.py' SHOT_APP_WAIT=60 SHOT_APP_EXITS=1 tools/dev/kwin-shot.sh build OUT2 dark-run-lens"""
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import uidrive as ui  # noqa: E402

os.makedirs(os.environ["UIDRIVE_OUT"], exist_ok=True)


def shell(method, *args):
    subprocess.run(["gdbus", "call", "--session", "--dest", "org.shelf.Shell", "--object-path", "/Shell", "--method", "org.shelf.Shell." + method, *args],
                   check=True, stdout=subprocess.DEVNULL)


for kind in ("picture", "board"):
    p = subprocess.Popen(["qml6", str(HERE / "lens-shot.qml"), "--", kind, "file://" + os.environ["LENS_PICTURE"]])
    time.sleep(4)
    ui.capture(f"{kind}-dock")
    for name, call in (("cc", ("ToggleControlCenter",)), ("menu", ("OpenMenu", "apple")), ("spotlight", ("ShowSpotlight", "q"))):
        shell(*call)
        time.sleep(3)
        ui.capture(f"{kind}-{name}")
        shell("CloseAll")
        time.sleep(1.5)
    p.terminate()
    p.wait()
ui.finish()
