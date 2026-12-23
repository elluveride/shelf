#!/usr/bin/env python3
"""Mock Secret Service (org.freedesktop.secrets) on the SESSION bus for shelf-net-agent's keychain tests.

Run it only inside a private dbus-run-session (private-system-bus.sh gives one); it refuses the real session bus
unless NETMOCK_PRIVATE_SYSTEM_BUS is set (i.e. it was started under private-system-bus.sh).
Plain sessions only. --locked: the default collection is locked (CreateItem would need a prompt).
Usage: mock-secrets.py [--ready FILE] [--locked]
"""
import argparse
import asyncio
import os
import sys

from dbus_next import Variant
from dbus_next.aio import MessageBus
from dbus_next.constants import BusType

from netmock import Mock, MockError

S = "org.freedesktop.Secret"
ROOT = "/org/freedesktop/secrets"
COLL = ROOT + "/collection/login"


class Secrets(Mock):
    def __init__(self, locked):
        super().__init__("org.freedesktop.secrets")
        self.locked = locked
        self.items = {}   # path -> (attributes, secret bytes)
        self.seq = 0
        self.add(ROOT, {S + ".Service": {}}, signal=False)
        self.add(COLL, {S + ".Collection": {"Locked": ("b", locked), "Label": ("s", "Login")}}, signal=False)
        self.method(S + ".Service", "OpenSession", self.open_session)
        self.method(S + ".Service", "SearchItems", self.search)
        self.method(S + ".Service", "ReadAlias", self.read_alias)
        self.method(S + ".Collection", "CreateItem", self.create)
        self.method(S + ".Item", "GetSecret", self.get_secret)
        self.method(S + ".Item", "Delete", self.delete)

    async def open_session(self, msg):
        alg, _ = msg.body
        if alg != "plain":
            raise MockError("org.freedesktop.DBus.Error.NotSupported", alg)
        return "vo", [Variant("s", ""), ROOT + "/session/1"]

    async def read_alias(self, msg):
        return "o", [COLL if msg.body[0] == "default" else "/"]

    async def search(self, msg):
        (want,) = msg.body
        hits = [p for p, (attrs, _) in self.items.items() if all(attrs.get(k) == v for k, v in want.items())]
        return "aoao", [[] if self.locked else hits, hits if self.locked else []]

    async def create(self, msg):
        props, secret, replace = msg.body
        if self.locked:
            return "oo", ["/", ROOT + "/prompt/1"]
        attrs = props[S + ".Item.Attributes"].value
        if replace:
            for p in [p for p, (a, _) in self.items.items() if a == attrs]:
                self.items.pop(p)
                self.objects.pop(p, None)
        self.seq += 1
        path = f"{COLL}/{self.seq}"
        self.items[path] = (attrs, bytes(secret[2]))
        self.add(path, {S + ".Item": {"Attributes": ("a{ss}", attrs),
                                      "Label": ("s", props[S + ".Item.Label"].value)}}, signal=False)
        return "oo", [path, "/"]

    async def get_secret(self, msg):
        if msg.path not in self.items or self.locked:
            raise MockError("org.freedesktop.Secret.Error.IsLocked" if self.locked else
                            "org.freedesktop.Secret.Error.NoSuchObject", msg.path)
        return "(oayays)", [[ROOT + "/session/1", b"", self.items[msg.path][1], "text/plain"]]

    async def delete(self, msg):
        self.items.pop(msg.path, None)
        self.objects.pop(msg.path, None)
        return "o", ["/"]

    async def run(self, ready_file=None):
        if not os.environ.get("NETMOCK_PRIVATE_SYSTEM_BUS"):
            print("mock-secrets: only under private-system-bus.sh (private session bus)", file=sys.stderr)
            sys.exit(2)
        self.bus = await MessageBus(bus_type=BusType.SESSION).connect()
        self.bus.add_message_handler(self._handler)
        await self.bus.request_name(self.name)
        if ready_file:
            with open(ready_file, "w") as f:
                f.write("ready\n")
        await self.bus.wait_for_disconnect()


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--ready")
    ap.add_argument("--locked", action="store_true")
    a = ap.parse_args()
    asyncio.run(Secrets(a.locked).run(a.ready))
