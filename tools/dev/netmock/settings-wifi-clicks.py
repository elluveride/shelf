#!/usr/bin/env python3
"""System Settings > Wi-Fi by mouse and keyboard, against mock-nm.py: join (refused, then right), an 802.1X login,
details, disconnect, forget (Cancel, then Forget), off and on.
  export UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir>; SHOT_PRE_CMD="python3 $PWD/tools/dev/netmock/settings-wifi-clicks.py" \\
  SHOT_DELAY=60 tools/dev/netmock/shots.sh build OUT light-settings:wifi      reads OUT/pre-*.log"""
import json
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from uidrive import ESC, TAB, capture, check, finish, key, mock_calls, move, type_text, window  # noqa: E402
import uidrive  # noqa: E402

TAG = os.environ.get("UIDRIVE_TAG", "settings")
time.sleep(5)
X, Y, _, _ = window("org.shelf.settings")
time.sleep(1)


def click(x, y, settle=0.6):
    uidrive.click(X + x, Y + y, settle)


def nm():
    with open(os.path.join(os.environ["NETMOCK_STATE"], "nm.json"), encoding="utf-8") as f:
        return json.load(f)


def adds():
    return [c["body"][0] for c in mock_calls("AddAndActivateConnection")]


SHOW, CANCEL, JOIN = (288, 368), (470, 402), (536, 402)           # the password sheet
MENU, ITEM1, ITEM2 = 699, 28, 50                                  # a row's … button; its menu's items below the row
OTHER = lambda i: 408 + 45 * i                                    # Brookwood, Brookwood-5G, Cafe Guest, Campus, ...
CURRENT = 54                                                      # the lists move down by the connected network's row

# join by the hover button; a refused password comes back
move(X + 450, Y + OTHER(0))
click(597, OTHER(0))
type_text("wrongpass")
click(*SHOW)
capture(f"{TAG}-1-join")
check("nothing is sent before Join", not adds())
click(*JOIN, settle=2.5)
capture(f"{TAG}-2-refused")
check("Join sends the password", adds()[-1]["802-11-wireless-security"].get("psk") == "wrongpass")
check("refused: not joined, not kept", nm()["active"] == "" and "Brookwood" not in nm()["saved"])
n = len(adds())
click(CANCEL[0], CANCEL[1] + 11)
capture(f"{TAG}-3-cancelled")
check("Cancel sends nothing", len(adds()) == n)
click(MENU, OTHER(0))
click(MENU - 40, OTHER(0) + ITEM1)
type_text("hunter22")
click(*JOIN, settle=2.5)
capture(f"{TAG}-4-connected")
check("joined", nm()["active"] == "Brookwood")

# 802.1X (Campus: the third of the others now that Brookwood is known; one more known row and the current one above)
campus = OTHER(2) + 45 + CURRENT
click(MENU, campus)
click(MENU - 40, campus + ITEM1)
type_text("tanner")
key(TAB)
type_text("secret12")
key(TAB)
type_text("wifi.school.edu")
capture(f"{TAG}-5-enterprise")
click(536, 454, settle=2.5)
capture(f"{TAG}-6-campus")
login = adds()[-1].get("802-1x", {})
check("802.1X login sent", (login.get("identity"), login.get("password"), login.get("domain-suffix-match"))
      == ("tanner", "secret12", "wifi.school.edu"), {k: v for k, v in login.items() if k != "password"})
check("802.1X joined", nm()["active"] == "Campus")

# details, disconnect
click(672, 156)
capture(f"{TAG}-7-details")
key(ESC)
check("Esc in details doesn't disconnect", nm()["active"] == "Campus")
click(672, 156)
click(448, 552, settle=1.5)
capture(f"{TAG}-8-disconnected")
check("Disconnect", nm()["active"] == "" and "Campus" in nm()["saved"])

# forget Brookwood (first known row)
row = 208
click(MENU, row)
click(MENU - 60, row + ITEM2)
capture(f"{TAG}-9-forget")
key(ESC)
check("Esc keeps the network", "Brookwood" in nm()["saved"])
click(MENU, row)
click(MENU - 60, row + ITEM2)
click(528, 376, settle=1.5)
capture(f"{TAG}-a-forgotten")
check("Forget deletes the profile", "Brookwood" not in nm()["saved"])

# off, on
click(688, 82, settle=1.2)
capture(f"{TAG}-b-off")
check("switch turns Wi-Fi off", nm()["enabled"] is False)
click(688, 82, settle=1.2)
check("and on", nm()["enabled"] is True)
finish()
