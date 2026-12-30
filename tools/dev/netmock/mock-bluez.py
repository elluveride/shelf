#!/usr/bin/env python3
"""Mock BlueZ (org.bluez) for Shelf's tests and harness shots (private bus only, see netmock.py).

Adapter hci0 with two paired devices (AirPods Pro connected, Magic Keyboard not); StartDiscovery brings two nearby
devices into range. Pair() calls the registered org.bluez.Agent1 like bluetoothd does:
  "Bose QC45"     RequestConfirmation(device, 123456)   (numeric comparison: "Is this code on ...")
  "Car Stereo"    RequestPinCode(device)                 (legacy PIN)
  "Keyboard K380" DisplayPasskey(device, 4821, 0) and waits for $NETMOCK_TYPED or 3 s
org.shelf.NetMock (path /org/shelf/NetMock): Calls(), Agent() -> s JSON, AddNearby(), Pair(s address) -> s JSON
(pair from the "remote" side, for tests). --no-adapter: org.bluez without a controller.
Usage: mock-bluez.py [--ready FILE] [--no-adapter] [--powered-off]
"""
import argparse
import asyncio
import json

from netmock import Mock, MockError

B = "org.bluez"
HCI = "/org/bluez/hci0"
A1 = B + ".Adapter1"
D1 = B + ".Device1"
AGENT = B + ".Agent1"

PAIRED = [("AA:BB:CC:00:00:01", "AirPods Pro", "audio-headphones", True),
          ("AA:BB:CC:00:00:02", "Magic Keyboard", "input-keyboard", False)]
NEARBY = [("11:22:33:00:00:01", "Bose QC45", "audio-headphones", -48, "confirm"),
          ("11:22:33:00:00:02", "Car Stereo", "audio-card", -60, "pin"),
          ("11:22:33:00:00:03", "Keyboard K380", "input-keyboard", -66, "display")]


def dev_path(addr):
    return f"{HCI}/dev_{addr.replace(':', '_')}"


class Bluez(Mock):
    def __init__(self, adapter=True, powered=True):
        super().__init__(B)
        self.om_root = "/"
        self.agent = {}
        self.modes = {}
        self.add("/org/bluez", {B + ".AgentManager1": {}}, signal=False)
        if adapter:
            self.add(HCI, {A1: {"Address": ("s", "00:1A:7D:DA:71:13"), "Name": ("s", "shelf"),
                                "Alias": ("s", "Taylor\u2019s PC"), "Powered": ("b", powered),
                                "Discovering": ("b", False), "Pairable": ("b", True)}}, signal=False)
            for addr, name, icon, connected in PAIRED:
                self.add(dev_path(addr), {D1: self._dev(addr, name, icon, paired=True, connected=connected)},
                         signal=False)
        for m in ("RegisterAgent", "UnregisterAgent", "RequestDefaultAgent"):
            self.method(B + ".AgentManager1", m, getattr(self, m.lower()))
        self.method(A1, "StartDiscovery", self.start_discovery)
        self.method(A1, "StopDiscovery", self.stop_discovery)
        self.method(A1, "RemoveDevice", self.remove_device)
        self.method(D1, "Connect", self.connect)
        self.method(D1, "Disconnect", self.disconnect)
        self.method(D1, "Pair", self.pair)
        self.method(D1, "CancelPairing", self.cancel_pairing)
        self.method("org.shelf.NetMock", "Agent", self.agent_info)
        self.method("org.shelf.NetMock", "AddNearby", self.add_nearby)
        self.method("org.shelf.NetMock", "Pair", self.remote_pair)
        self.pairing = {}

    @staticmethod
    def _dev(addr, name, icon, paired, connected, rssi=None):
        d = {"Address": ("s", addr), "Name": ("s", name), "Alias": ("s", name), "Icon": ("s", icon),
             "Paired": ("b", paired), "Bonded": ("b", paired), "Trusted": ("b", paired),
             "Connected": ("b", connected), "Adapter": ("o", HCI)}
        if rssi is not None:
            d["RSSI"] = ("n", rssi)
        return d

    def _require(self, path):
        if path not in self.objects or D1 not in self.objects[path]:
            raise MockError("org.freedesktop.DBus.Error.UnknownObject", path)

    async def registeragent(self, msg):
        path, cap = msg.body
        self.agent = {"sender": msg.sender, "path": path, "capability": cap, "default": False}
        return "", []

    async def unregisteragent(self, msg):
        self.agent = {}
        return "", []

    async def requestdefaultagent(self, msg):
        if not self.agent:
            raise MockError("org.bluez.Error.DoesNotExist", "No agent")
        self.agent["default"] = True
        return "", []

    async def agent_info(self, msg):
        return "s", [json.dumps(self.agent)]

    async def add_nearby(self, msg=None):
        for addr, name, icon, rssi, mode in NEARBY:
            if dev_path(addr) not in self.objects:
                self.modes[dev_path(addr)] = mode
                self.add(dev_path(addr), {D1: self._dev(addr, name, icon, False, False, rssi)})
        return "", []

    async def start_discovery(self, msg):
        if HCI not in self.objects:
            raise MockError("org.bluez.Error.NotReady", "no adapter")
        self.set(HCI, A1, "Discovering", True)
        await asyncio.sleep(0.2)
        await self.add_nearby()
        return "", []

    async def stop_discovery(self, msg):
        self.set(HCI, A1, "Discovering", False)
        return "", []

    async def remove_device(self, msg):
        (path,) = msg.body
        self._require(path)
        self.remove(path)
        return "", []

    async def connect(self, msg):
        self._require(msg.path)
        if not self.get(msg.path, D1, "Paired"):
            raise MockError("org.bluez.Error.Failed", "br-connection-profile-unavailable")
        await asyncio.sleep(0.2)
        self.set(msg.path, D1, "Connected", True)
        return "", []

    async def disconnect(self, msg):
        self._require(msg.path)
        self.set(msg.path, D1, "Connected", False)
        return "", []

    async def _ask_agent(self, path):
        if not self.agent:
            raise MockError("org.bluez.Error.AuthenticationFailed", "no agent")
        mode = self.modes.get(path, "confirm")
        dest, apath = self.agent["sender"], self.agent["path"]
        if mode == "confirm":
            ok, body = await self.call(dest, apath, AGENT, "RequestConfirmation", "ou", [path, 123456])
        elif mode == "pin":
            ok, body = await self.call(dest, apath, AGENT, "RequestPinCode", "o", [path])
            if ok and body[0] != "0000":
                ok, body = False, ("org.bluez.Error.AuthenticationFailed", "wrong PIN")
        else:
            ok, body = await self.call(dest, apath, AGENT, "DisplayPasskey", "ouq", [path, 4821, 0])
            if ok:
                await asyncio.sleep(3)   # "the user types it on the keyboard"
                if self.pairing.get(path) == "cancelled":
                    ok, body = False, ("org.bluez.Error.AuthenticationCanceled", "cancelled")
                else:
                    await self.call(dest, apath, AGENT, "Cancel")   # bluetoothd closes the display when done
        if not ok:
            name = body[0]
            raise MockError("org.bluez.Error.AuthenticationCanceled" if name.endswith("Canceled")
                            else "org.bluez.Error.AuthenticationRejected" if name.endswith("Rejected")
                            else name, body[1] if len(body) > 1 else "")
        self.set(path, D1, "Paired", True)
        self.set(path, D1, "Bonded", True)
        return mode

    async def pair(self, msg):
        self._require(msg.path)
        self.pairing[msg.path] = "pairing"
        try:
            await self._ask_agent(msg.path)
        finally:
            self.pairing.pop(msg.path, None)
        return "", []

    async def cancel_pairing(self, msg):
        self.pairing[msg.path] = "cancelled"
        return "", []

    async def remote_pair(self, msg):
        (addr,) = msg.body
        path = dev_path(addr)
        try:
            self._require(path)
            mode = await self._ask_agent(path)
            return "s", [json.dumps({"ok": True, "mode": mode})]
        except MockError as e:
            return "s", [json.dumps({"ok": False, "error": e.name})]


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--ready")
    ap.add_argument("--no-adapter", action="store_true")
    ap.add_argument("--powered-off", action="store_true")
    a = ap.parse_args()
    asyncio.run(Bluez(adapter=not a.no_adapter, powered=not a.powered_off).run(a.ready))
