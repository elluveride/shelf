#!/usr/bin/env python3
"""Mock AccountsService (org.freedesktop.Accounts) for Shelf's tests and harness shots (private bus only, see netmock.py).

The user running it (no full name yet, administrator) and "sam". SetRealName and SetIconFile work like the daemon's, for
the caller's own account only; the name "Refused" is turned down like a polkit denial.
Usage: mock-accounts.py [--ready FILE]
"""
import argparse
import asyncio
import os
import pwd

from netmock import Mock, MockError

A = "org.freedesktop.Accounts"
U = A + ".User"


class Accounts(Mock):
    def __init__(self):
        super().__init__(A)
        me = pwd.getpwuid(os.getuid())
        self.me = f"/org/freedesktop/Accounts/User{me.pw_uid}"
        self.add("/org/freedesktop/Accounts", {A: {"DaemonVersion": ("s", "26.27.3")}}, signal=False)
        self.user(me.pw_uid, me.pw_name, "", 1)
        self.user(me.pw_uid + 1, "sam", "Sam Lee", 0)
        self.method(A, "ListCachedUsers", self.list_users)
        self.method(U, "SetRealName", self.set_real_name)
        self.method(U, "SetIconFile", self.set_icon_file)

    def user(self, uid, login, name, kind):
        self.add(f"/org/freedesktop/Accounts/User{uid}",
                 {U: {"Uid": ("t", uid), "UserName": ("s", login), "RealName": ("s", name), "AccountType": ("i", kind),
                      "IconFile": ("s", ""), "SystemAccount": ("b", False)}}, signal=False)

    async def list_users(self, msg):
        return "ao", [[p for p, i in self.objects.items() if U in i]]

    def own(self, msg):
        if msg.path != self.me or msg.body == ["Refused"]:
            raise MockError(A + ".Error.PermissionDenied", "Not authorized")

    async def set_real_name(self, msg):
        self.own(msg)
        self.set(msg.path, U, "RealName", msg.body[0])
        return "", []

    async def set_icon_file(self, msg):
        self.own(msg)
        if not os.path.isfile(msg.body[0]):
            raise MockError(A + ".Error.Failed", "no such file")
        self.set(msg.path, U, "IconFile", msg.body[0])
        return "", []


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--ready")
    a = ap.parse_args()
    asyncio.run(Accounts().run(a.ready))
