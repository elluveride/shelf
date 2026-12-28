#!/usr/bin/env python3
"""Mock UPower (private bus only, see netmock.py): the DisplayDevice of a laptop, or of a desktop PC with --no-battery.

org.shelf.NetMock (path /org/shelf/NetMock): Charge(d percent, u state)   state 1 = charging, 2 = discharging, 4 = full
Usage: mock-upower.py [--ready FILE] [--no-battery] [--percent N]"""
import argparse
import asyncio

from netmock import Mock

U = "org.freedesktop.UPower"
DISPLAY = "/org/freedesktop/UPower/devices/DisplayDevice"


class UPower(Mock):
    def __init__(self, battery=True, percent=50.0):
        super().__init__(U)
        self.add("/org/freedesktop/UPower", {U: {"OnBattery": ("b", battery), "LidIsPresent": ("b", battery)}}, signal=False)
        self.add(DISPLAY, {U + ".Device": {"Type": ("u", 2 if battery else 0), "IsPresent": ("b", battery), "Percentage": ("d", percent if battery else 0.0),
                                           "State": ("u", 2 if battery else 0), "WarningLevel": ("u", 1)}}, signal=False)
        self.method("org.shelf.NetMock", "Charge", self.charge)
        self.method(U, "EnumerateDevices", self.devices)

    async def charge(self, msg):
        percent, state = msg.body
        self.set(DISPLAY, U + ".Device", "Percentage", percent)
        self.set(DISPLAY, U + ".Device", "State", state)
        return "", []

    async def devices(self, msg):
        return "ao", [[]]


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--ready")
    p.add_argument("--no-battery", action="store_true")
    p.add_argument("--percent", type=float, default=50.0)
    a = p.parse_args()
    asyncio.run(UPower(not a.no_battery, a.percent).run(a.ready))
