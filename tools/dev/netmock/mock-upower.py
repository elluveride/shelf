#!/usr/bin/env python3
"""Mock UPower (private bus only, see netmock.py): the DisplayDevice of a laptop, or of a desktop PC with --no-battery.

org.shelf.NetMock (path /org/shelf/NetMock): Charge(d percent, u state)   state 1 = charging, 2 = discharging, 4 = full
--history: also the battery itself with what it did in the last seven days, and a mouse whose battery is not the computer's.
Usage: mock-upower.py [--ready FILE] [--no-battery] [--percent N] [--history]"""
import argparse
import asyncio
import time

from netmock import Mock

U = "org.freedesktop.UPower"
DISPLAY = "/org/freedesktop/UPower/devices/DisplayDevice"


class UPower(Mock):
    def __init__(self, battery=True, percent=50.0, history=False):
        super().__init__(U)
        self.add("/org/freedesktop/UPower", {U: {"OnBattery": ("b", battery), "LidIsPresent": ("b", battery)}}, signal=False)
        self.add(DISPLAY, {U + ".Device": {"Type": ("u", 2 if battery else 0), "IsPresent": ("b", battery), "Percentage": ("d", percent if battery else 0.0),
                                           "State": ("u", 2 if battery else 0), "WarningLevel": ("u", 1)}}, signal=False)
        self.method("org.shelf.NetMock", "Charge", self.charge)
        self.method(U, "EnumerateDevices", self.devices)
        self.paths = []
        if history:
            for name, supply in (("battery_BAT0", True), ("mouse_dev_0", False)):
                self.paths.append(f"/org/freedesktop/UPower/devices/{name}")
                self.add(self.paths[-1], {U + ".Device": {"Type": ("u", 2 if supply else 5), "IsPresent": ("b", True), "PowerSupply": ("b", supply), "HasHistory": ("b", True),
                                                          "Percentage": ("d", percent if supply else 7.0), "State": ("u", 2)}}, signal=False)
        self.percent = percent
        self.method(U + ".Device", "GetHistory", self.history)

    async def charge(self, msg):
        percent, state = msg.body
        self.set(DISPLAY, U + ".Device", "Percentage", percent)
        self.set(DISPLAY, U + ".Device", "State", state)
        return "", []

    async def devices(self, msg):
        return "ao", [self.paths]

    async def history(self, msg):
        kind, span, _ = msg.body
        if kind != "charge" or msg.path != self.paths[0]:
            return "a(udu)", [[]]
        # like a working day: from 8 to 18 o'clock 9 % an hour, a charge at noon and in the evening, off at night
        now, out, level = int(time.time()), [], 100.0
        for at in range(now - min(span, 7 * 86400), now, 600):
            hour = time.localtime(at).tm_hour
            if hour < 8:
                if not out or out[-1][2]:
                    out.append([at, 0.0, 0])
                continue
            charging = hour in (12, 19, 20, 21, 22, 23)
            level = min(100.0, level + 9) if charging else max(5.0, level - 1.5)
            out.append([at, level, 1 if charging and level < 100 else 4 if charging else 2])
        out.append([now, self.percent, 2])
        return "a(udu)", [out[::-1]]


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--ready")
    p.add_argument("--no-battery", action="store_true")
    p.add_argument("--percent", type=float, default=50.0)
    p.add_argument("--history", action="store_true")
    a = p.parse_args()
    asyncio.run(UPower(not a.no_battery, a.percent, a.history).run(a.ready))
