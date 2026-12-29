#!/usr/bin/env python3
"""Mock of everything on the system bus that has to do with users (private bus only, see netmock.py): AccountsService
(org.freedesktop.Accounts), logind (org.freedesktop.login1: users, sessions, ActivateSession) and SDDM's seat
(org.freedesktop.DisplayManager.Seat.SwitchToGreeter).

The user running it (no full name yet, administrator) and "sam". Like the daemon, it deletes and demotes whoever it is told
to: never asking for anything dangerous is the client's job, and the tests read from the calls that it doesn't.
org.shelf.NetMock.Set KEY VALUE on /org/shelf/NetMock changes how it behaves while it runs:
  mode       ""      changes are made
             deny    polkit says no (cancelled, or three wrong passwords)
             half    a new account is made, but its password is refused
             hang    reads are answered, changes never
             silent  nothing is ever answered
             ask     a polkit agent decides, through mock-polkit.py
  logged-in          uids with a session, separated by commas (default: the caller); "none answers" = logind hangs
  greeter            1: a login window is already open on the seat (session "g1")
The full name "Refused" is turned down like a polkit denial.
NETMOCK_LONG=1 adds two people, one with a very long and one with an Arabic name.
Usage: mock-accounts.py [--ready FILE] [--homes DIR]
"""
import argparse
import asyncio
import os
import pwd

from dbus_next import Message

from netmock import CONTROL, Mock, MockError

A = "org.freedesktop.Accounts"
U = A + ".User"
L = "org.freedesktop.login1"
D = "org.freedesktop.DisplayManager"
DENIED = A + ".Error.PermissionDenied"
ADMIN = "org.freedesktop.accounts.user-administration"
INTERACTIVE = 0x4   # ALLOW_INTERACTIVE_AUTHORIZATION: without it the daemon never asks


class Accounts(Mock):
    def __init__(self, homes):
        super().__init__(A)
        self.names = [L, D]
        self.homes = homes
        self.state = {"mode": "", "logged-in": str(os.getuid()), "greeter": ""}
        me = pwd.getpwuid(os.getuid())
        self.me = f"/org/freedesktop/Accounts/User{me.pw_uid}"
        self.next_uid = me.pw_uid + 2
        self.add("/org/freedesktop/Accounts", {A: {"DaemonVersion": ("s", "26.27.3")}}, signal=False)
        self.add("/org/freedesktop/DisplayManager/Seat0",
                 {D + ".Seat": {"CanSwitch": ("b", True), "HasGuestAccount": ("b", False)}}, signal=False)
        self.user(me.pw_uid, me.pw_name, "", 1)
        self.user(me.pw_uid + 1, "sam", "Sam Lee", 0)
        if os.environ.get("NETMOCK_LONG"):   # names no layout is made for (tools/dev/long-names.py)
            self.next_uid += 2
            self.user(me.pw_uid + 2, "maximiliana", "Maximiliana Theodora Konstantinopolitanskaya-Featherstonehaugh of Lower Saxony", 0)
            self.user(me.pw_uid + 3, "noor", "\u0646\u0648\u0631 \u0639\u0628\u062f \u0627\u0644\u0631\u062d\u0645\u0646", 0)
        for iface, name, fn in (
                (A, "ListCachedUsers", self.list_users), (A, "CreateUser", self.create), (A, "DeleteUser", self.delete),
                (U, "SetRealName", self.set_real_name), (U, "SetIconFile", self.set_icon_file),
                (U, "SetPassword", self.set_password), (U, "SetAccountType", self.set_type),
                (L + ".Manager", "ListUsers", self.logind_users), (L + ".Manager", "ListSessions", self.logind_sessions),
                (L + ".Manager", "ActivateSession", self.activate), (D + ".Seat", "SwitchToGreeter", self.switch),
                (CONTROL, "Set", self.control)):
            self.method(iface, name, fn)

    def user(self, uid, login, name, kind, locked=False):
        path = f"/org/freedesktop/Accounts/User{uid}"
        self.add(path, {U: {"Uid": ("t", uid), "UserName": ("s", login), "RealName": ("s", name), "AccountType": ("i", kind),
                            "IconFile": ("s", ""), "SystemAccount": ("b", False), "HomeDirectory": ("s", os.path.join(self.homes, login)),
                            "Locked": ("b", locked), "PasswordMode": ("i", 0), "UsesHomed": ("b", False),
                            "LocalAccount": ("b", True)}}, signal=False)
        return path

    async def control(self, msg):
        key, value = msg.body
        self.state[key] = value
        return "", []

    async def answering(self):
        if self.state["mode"] == "silent":
            await asyncio.Event().wait()

    async def allowed(self, msg, action=ADMIN, message="Authentication is required to change user data"):
        await self.answering()
        mode = self.state["mode"]
        if mode == "hang":
            await asyncio.Event().wait()
        if not msg.flags.value & INTERACTIVE:
            raise MockError(DENIED, "Authentication is required")
        if mode == "deny":
            raise MockError(DENIED, "Not authorized")
        if mode == "ask":
            ok, answer = await self.call("org.freedesktop.PolicyKit1", "/org/shelf/NetMock", "org.shelf.MockPolkit", "Ask",
                                         "ss", [action, message])
            if not ok or not answer[0]:
                raise MockError(DENIED, "Not authorized")

    def announce(self, member, path):
        self.bus.send(Message.new_signal("/org/freedesktop/Accounts", A, member, "o", [path]))

    async def activate(self, msg):
        await self.answering()
        return "", []

    async def switch(self, msg):
        await self.answering()
        if self.state["mode"] == "deny":
            raise MockError("org.freedesktop.DBus.Error.AccessDenied", "Not allowed")
        return "", []

    async def logind_users(self, msg):
        await self.answering()
        if self.state["logged-in"] == "none answers":
            await asyncio.Event().wait()
        uids = [int(u) for u in self.state["logged-in"].split(",") if u]
        return "a(uso)", [[[u, f"user{u}", f"/org/freedesktop/login1/user/_{u}"] for u in uids]]

    async def logind_sessions(self, msg):
        await self.answering()
        me = pwd.getpwuid(os.getuid())
        sessions = [["1", me.pw_uid, me.pw_name, "seat0", "/org/freedesktop/login1/session/_31"]]
        if self.state["greeter"]:
            sessions.append(["g1", 969, "sddm", "seat0", "/org/freedesktop/login1/session/g1"])
            self.objects["/org/freedesktop/login1/session/g1"] = {L + ".Session": {"Class": ("s", "greeter")}}
        return "a(susso)", [sessions]

    async def list_users(self, msg):
        await self.answering()
        return "ao", [[p for p, i in self.objects.items() if U in i]]

    async def create(self, msg):
        await self.allowed(msg)
        login, name, kind = msg.body
        if any(self.get(p, U, "UserName") == login for p, i in self.objects.items() if U in i):
            raise MockError(A + ".Error.UserExists", f"A user with name '{login}' already exists")
        path = self.user(self.next_uid, login, name, kind, locked=True)
        self.next_uid += 1
        self.announce("UserAdded", path)
        return "o", [path]

    async def delete(self, msg):
        await self.allowed(msg)
        path = f"/org/freedesktop/Accounts/User{msg.body[0]}"
        if path not in self.objects:
            raise MockError(A + ".Error.UserDoesNotExist", f"No user with uid {msg.body[0]} found")
        del self.objects[path]
        self.announce("UserDeleted", path)
        return "", []

    async def set_password(self, msg):
        if self.state["mode"] == "half":
            raise MockError(DENIED, "Not authorized")
        if msg.path == self.me:
            await self.allowed(msg, "org.freedesktop.accounts.change-own-password",
                               "Authentication is required to change your own password")
        else:
            await self.allowed(msg)
        self.set(msg.path, U, "Locked", False)
        self.set(msg.path, U, "PasswordMode", 0)
        return "", []

    async def set_type(self, msg):
        await self.allowed(msg)
        self.set(msg.path, U, "AccountType", msg.body[0])
        return "", []

    def own(self, msg):
        if msg.path != self.me or msg.body == ["Refused"]:
            raise MockError(DENIED, "Not authorized")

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
    ap.add_argument("--homes", default="/home")
    a = ap.parse_args()
    asyncio.run(Accounts(a.homes).run(a.ready))
