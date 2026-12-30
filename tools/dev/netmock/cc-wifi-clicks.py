#!/usr/bin/env python3
"""Control Center > Wi-Fi's password field by mouse: Show password, Cancel, Join (and a refused password).
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>; SHOT_PRE_CMD="python3 $PWD/tools/dev/netmock/cc-wifi-clicks.py" \\
  SHOT_DELAY=30 tools/dev/netmock/shots.sh build OUT dark-cc:wifi      1440x900; reads OUT/pre-*.log"""
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from uidrive import capture, check, click, finish, mock_calls, type_text  # noqa: E402

from PIL import Image  # noqa: E402

TAG = os.environ.get("UIDRIVE_TAG", "cc")
ROW = (1217, 232)          # Birchwood
FIELD, SHOW, CANCEL, JOIN = (1290, 265), (1188, 292), (1309, 317), (1379, 317)


def differs(a, b, box):
    x, y = (Image.open(p).convert("RGB").crop(box) for p in (a, b))
    return sum(abs(p - q) > 40 for s, t in zip(x.getdata(), y.getdata()) for p, q in zip(s, t))


time.sleep(4)
adds = lambda: mock_calls("AddAndActivateConnection")
closed = capture(f"{TAG}-0-list")
click(*ROW)
type_text("Hunter22")
masked = capture(f"{TAG}-1-masked")
check("row click opens the field", differs(closed, masked, (1181, 250, 1411, 330)) > 200)
click(*SHOW)
shown = capture(f"{TAG}-2-shown")
box = (1184, 254, 1400, 277)
check("Show password (box) reveals the text", differs(masked, shown, box) > 60, differs(masked, shown, box))
click(SHOW[0] + 50, SHOW[1])
again = capture(f"{TAG}-3-masked-again")
check("Show password (label) hides it again", differs(shown, again, box) > 60 and differs(masked, again, box) < 60)
click(*CANCEL)
gone = capture(f"{TAG}-4-cancelled")
check("Cancel folds the field", differs(closed, gone, (1150, 250, 1411, 330)) < 60)
check("Cancel joins nothing", not adds())
click(*ROW)
click(*JOIN)
check("Join does nothing without a password", not adds())
type_text("wrongpass")
click(*JOIN, settle=2.5)
refused = capture(f"{TAG}-5-refused")
check("Join sends the typed password", [a["body"][0]["802-11-wireless-security"]["psk"] for a in adds()] == ["wrongpass"])
type_text("hunter22")          # the refused text is selected: typing replaces it
capture(f"{TAG}-6-retyped")
# the red line moved the buttons down by its height + one gap
click(JOIN[0], JOIN[1] + 19, settle=2.5)
check("Join after a refusal sends the new one", [a["body"][0]["802-11-wireless-security"]["psk"] for a in adds()] == ["wrongpass", "hunter22"],
      [a["body"][0]["802-11-wireless-security"]["psk"] for a in adds()])
capture(f"{TAG}-7-joined")
finish()
