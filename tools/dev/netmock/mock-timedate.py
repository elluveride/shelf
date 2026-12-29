#!/usr/bin/env python3
"""Mock of systemd's org.freedesktop.timedate1 (private bus only, see netmock.py): NTP on or off, never this computer's clock.
Like the real one it wants SetNTP's "interactive" argument before it asks for a password.
org.shelf.NetMock.Set mode deny: the password dialog was cancelled; broken: another error; ask: a polkit agent decides
(mock-polkit.py); "": changed.
Usage: mock-timedate.py [--ready FILE]"""
import argparse
import asyncio

from netmock import CONTROL, Mock, MockError

T = "org.freedesktop.timedate1"
PATH = "/org/freedesktop/timedate1"


class TimeDate(Mock):
    def __init__(self):
        super().__init__(T)
        self.mode = ""
        self.add(PATH, {T: {"NTP": ("b", True), "CanNTP": ("b", True), "Timezone": ("s", "America/Phoenix")}}, signal=False)
        self.method(T, "SetNTP", self.set_ntp)
        self.method(CONTROL, "Set", self.control)

    async def control(self, msg):
        self.mode = msg.body[1]
        return "", []

    async def set_ntp(self, msg):
        on, interactive = msg.body
        if not interactive:
            raise MockError("org.freedesktop.DBus.Error.InteractiveAuthorizationRequired", "Interactive authentication required.")
        if self.mode == "deny":
            raise MockError("org.freedesktop.DBus.Error.AccessDenied", "Access denied")
        if self.mode == "broken":
            raise MockError("org.freedesktop.systemd1.NoSuchUnit", "Unit systemd-timesyncd.service not found.")
        if self.mode == "ask":
            ok, answer = await self.call("org.freedesktop.PolicyKit1", "/org/shelf/NetMock", "org.shelf.MockPolkit", "Ask",
                                         "ss", [T + ".set-ntp", "Authentication is required to control whether network time synchronization shall be enabled."])
            if not ok or not answer[0]:
                raise MockError("org.freedesktop.DBus.Error.AccessDenied", "Access denied")
        self.set(PATH, T, "NTP", on)
        return "", []


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--ready")
    asyncio.run(TimeDate().run(ap.parse_args().ready))
