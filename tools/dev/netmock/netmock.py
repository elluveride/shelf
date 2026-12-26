"""Tiny low-level D-Bus mock framework for Shelf's networking tests (python-dbus-next, no python-dbusmock needed).

Objects are {path: {interface: {prop: (signature, value)}}}; methods are registered per (interface, member) as
async callables taking the Message and returning (signature, body) or raising MockError. Standard
org.freedesktop.DBus.Properties (Get/GetAll/Set + PropertiesChanged) and ObjectManager.GetManagedObjects are
built in. Every incoming call is appended to `calls` (readable over org.shelf.NetMock.Calls) so tests can assert
exactly what the client sent.

These mocks must only ever run on a private bus: `refuse_real_system_bus()` exits when DBUS_SYSTEM_BUS_ADDRESS is
unset or names the real system socket.
"""
import asyncio
import json
import os
import sys

from dbus_next import Message, MessageType, Variant
from dbus_next.aio import MessageBus
from dbus_next.constants import BusType

PROPS = "org.freedesktop.DBus.Properties"
OM = "org.freedesktop.DBus.ObjectManager"
CONTROL = "org.shelf.NetMock"


class MockError(Exception):
    def __init__(self, name, text=""):
        super().__init__(text)
        self.name = name
        self.text = text


def refuse_real_system_bus():
    addr = os.environ.get("DBUS_SYSTEM_BUS_ADDRESS", "")
    if not addr or "/run/dbus/system_bus_socket" in addr or "/var/run/dbus" in addr:
        print("netmock: refusing to run without a private DBUS_SYSTEM_BUS_ADDRESS", file=sys.stderr)
        sys.exit(2)


def plain(v):
    """Variant/bytes trees -> JSON-able values (bytes as utf-8 text)."""
    if isinstance(v, Variant):
        return plain(v.value)
    if isinstance(v, (bytes, bytearray)):
        return bytes(v).decode("utf-8", "replace")
    if isinstance(v, dict):
        return {str(k): plain(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return [plain(x) for x in v]
    return v


class Mock:
    def __init__(self, name):
        self.name = name
        self.names = []       # further services the same process answers for
        self.objects = {}
        self.methods = {}
        self.calls = []
        self.bus = None
        self.om_root = None   # path that answers GetManagedObjects
        self.method(CONTROL, "Calls", self._calls)
        self.method(CONTROL, "ClearCalls", self._clear)

    def method(self, iface, member, fn):
        self.methods[(iface, member)] = fn

    def add(self, path, ifaces, signal=True):
        self.objects[path] = ifaces
        if signal and self.om_root and self.bus:
            body = {i: {k: Variant(s, v) for k, (s, v) in p.items()} for i, p in ifaces.items()}
            self.bus.send(Message.new_signal(self.om_root, OM, "InterfacesAdded", "oa{sa{sv}}", [path, body]))

    def remove(self, path):
        ifaces = self.objects.pop(path, {})
        if self.om_root and self.bus:
            self.bus.send(Message.new_signal(self.om_root, OM, "InterfacesRemoved", "oas", [path, list(ifaces)]))

    def set(self, path, iface, prop, value, signal=True):
        sig, _ = self.objects[path][iface][prop]
        self.objects[path][iface][prop] = (sig, value)
        if signal and self.bus:
            self.bus.send(Message.new_signal(path, PROPS, "PropertiesChanged", "sa{sv}as",
                                             [iface, {prop: Variant(sig, value)}, []]))

    def get(self, path, iface, prop):
        return self.objects[path][iface][prop][1]

    async def _calls(self, msg):
        return "s", [json.dumps(self.calls)]

    async def _clear(self, msg):
        self.calls.clear()
        return "", []

    async def _dispatch(self, msg):
        try:
            if msg.interface == PROPS:
                res = self._props(msg)
            elif msg.interface == OM and msg.member == "GetManagedObjects" and msg.path == self.om_root:
                tree = {p: {i: {k: Variant(s, v) for k, (s, v) in props.items()} for i, props in ifs.items()}
                        for p, ifs in self.objects.items()}
                res = ("a{oa{sa{sv}}}", [tree])
            else:
                fn = self.methods.get((msg.interface, msg.member))
                if not fn:
                    raise MockError("org.freedesktop.DBus.Error.UnknownMethod", f"{msg.interface}.{msg.member}")
                res = await fn(msg)
            sig, body = res
            reply = Message.new_method_return(msg, sig, body)
        except MockError as e:
            reply = Message.new_error(msg, e.name, e.text)
        except Exception as e:   # noqa: BLE001 - a mock bug must reach the client as an error, not hang it
            reply = Message.new_error(msg, "org.shelf.NetMock.Error", repr(e))
        if not (msg.flags & 0x1):   # NO_REPLY_EXPECTED
            self.bus.send(reply)

    def _props(self, msg):
        if msg.member == "Get":
            iface, prop = msg.body
            try:
                sig, v = self.objects[msg.path][iface][prop]
            except KeyError:
                raise MockError("org.freedesktop.DBus.Error.InvalidArgs", f"no {iface}.{prop} on {msg.path}")
            return "v", [Variant(sig, v)]
        if msg.member == "GetAll":
            (iface,) = msg.body
            props = self.objects.get(msg.path, {}).get(iface, {})
            return "a{sv}", [{k: Variant(s, v) for k, (s, v) in props.items()}]
        if msg.member == "Set":
            iface, prop, var = msg.body
            if prop not in self.objects.get(msg.path, {}).get(iface, {}):
                raise MockError("org.freedesktop.DBus.Error.InvalidArgs", prop)
            hook = self.methods.get((iface, "Set:" + prop))
            self.set(msg.path, iface, prop, var.value)
            if hook:
                asyncio.ensure_future(hook(msg))
            return "", []
        raise MockError("org.freedesktop.DBus.Error.UnknownMethod", msg.member)

    def _handler(self, msg):
        if msg.message_type != MessageType.METHOD_CALL:
            return None
        if msg.interface not in ("org.freedesktop.DBus.Introspectable", "org.freedesktop.DBus.Peer"):
            self.calls.append({"sender": msg.sender, "path": msg.path, "interface": msg.interface,
                               "member": msg.member, "body": plain(msg.body)})
        if msg.interface == "org.freedesktop.DBus.Introspectable":
            return Message.new_method_return(msg, "s", ["<node/>"])
        asyncio.ensure_future(self._dispatch(msg))
        return True

    async def call(self, dest, path, iface, member, sig="", body=None, timeout=None):
        """Call a client object (an agent): returns (ok, body-or-(errname, text))."""
        reply = await self.bus.call(Message(destination=dest, path=path, interface=iface, member=member,
                                            signature=sig, body=body or []))
        if reply.message_type == MessageType.ERROR:
            return False, (reply.error_name, (reply.body or [""])[0])
        return True, reply.body

    async def run(self, ready_file=None):
        refuse_real_system_bus()
        self.bus = await MessageBus(bus_type=BusType.SYSTEM).connect()
        self.bus.add_message_handler(self._handler)
        for name in [self.name, *self.names]:
            await self.bus.request_name(name)
        if ready_file:
            with open(ready_file, "w") as f:
                f.write("ready\n")
        await self.bus.wait_for_disconnect()
