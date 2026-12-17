#!/usr/bin/env python3
"""Mock NetworkManager for Shelf's tests and harness shots (private bus only, see netmock.py).

One Wi-Fi device (wlan0) with a few access points, saved connections, AddAndActivateConnection /
ActivateConnection, and the AgentManager that secret agents register with. org.shelf.NetMock (path /org/shelf/NetMock)
lets a test act as NetworkManager asking the registered agent for a secret:
  AskSecrets(s ssid, s setting, as hints, u flags) -> s   JSON {"ok": bool, "secrets"|"error": ...}
  CancelSecrets(s ssid, s setting)
  Agent() -> s  the registered agent's {"sender", "identifier"} or {}
State for the fake nmcli (harness) is written to $NETMOCK_STATE/nm.json when NETMOCK_STATE is set.
Usage: mock-nm.py [--ready FILE]
"""
import argparse
import asyncio
import json
import os

from dbus_next import Variant

from netmock import Mock, MockError, plain

NM = "org.freedesktop.NetworkManager"
BASE = "/org/freedesktop/NetworkManager"
DEV = BASE + "/Devices/1"

# ssid, strength, Flags, WpaFlags, RsnFlags (NM80211Ap*): WPA2-PSK, WPA3-SAE, open, enterprise, WEP
APS = [
    ("Brookwood", 82, 1, 0, 0x188),
    ("Brookwood-5G", 64, 1, 0, 0x488),
    ("Cafe Guest", 55, 0, 0, 0),
    ("Campus", 40, 1, 0, 0x288),
    ("Old Router", 30, 1, 0, 0),
]
SAVED = {"Home": ("wpa-psk", 0)}   # a saved profile whose AP is "in range" as well


class NetworkManager(Mock):
    def __init__(self):
        super().__init__(NM)
        self.agent = {}
        self.active_ssid = ""
        self.conn_seq = 0
        self.add(BASE, {NM: {"WirelessEnabled": ("b", True), "Version": ("s", "1.58.1-mock")}}, signal=False)
        self.add(DEV, {NM + ".Device": {"DeviceType": ("u", 2), "Interface": ("s", "wlan0")},
                       NM + ".Device.Wireless": {}}, signal=False)
        self.add(BASE + "/Devices/2", {NM + ".Device": {"DeviceType": ("u", 1), "Interface": ("s", "eth0")}},
                 signal=False)
        self.aps = []
        for i, (ssid, strength, f, w, r) in enumerate(APS + [("Home", 70, 1, 0, 0x188)]):
            path = f"{BASE}/AccessPoint/{i + 1}"
            self.aps.append(path)
            self.add(path, {NM + ".AccessPoint": {"Ssid": ("ay", ssid.encode()), "Strength": ("y", strength),
                                                  "Flags": ("u", f), "WpaFlags": ("u", w), "RsnFlags": ("u", r)}},
                     signal=False)
        self.connections = {}
        for ssid, (km, _) in SAVED.items():
            self._new_connection({"connection": {"id": Variant("s", ssid), "type": Variant("s", "802-11-wireless")},
                                  "802-11-wireless": {"ssid": Variant("ay", ssid.encode())},
                                  "802-11-wireless-security": {"key-mgmt": Variant("s", km)}})
        self.method(NM, "GetDevices", self.get_devices)
        self.method(NM, "GetAllDevices", self.get_devices)
        self.method(NM, "ActivateConnection", self.activate)
        self.method(NM, "AddAndActivateConnection", self.add_and_activate)
        self.method(NM + ".Device.Wireless", "GetAllAccessPoints", self.get_aps)
        self.method(NM + ".Device.Wireless", "GetAccessPoints", self.get_aps)
        self.method(NM + ".Settings", "ListConnections", self.list_connections)
        self.method(NM + ".Settings.Connection", "GetSettings", self.get_settings)
        self.method(NM + ".AgentManager", "Register", self.register)
        self.method(NM + ".AgentManager", "RegisterWithCapabilities", self.register)
        self.method(NM + ".AgentManager", "Unregister", self.unregister)
        self.method("org.shelf.NetMock", "AskSecrets", self.ask_secrets)
        self.method("org.shelf.NetMock", "CancelSecrets", self.cancel_secrets)
        self.method("org.shelf.NetMock", "Agent", self.agent_info)
        self.write_state()

    def _new_connection(self, settings):
        self.conn_seq += 1
        path = f"{BASE}/Settings/{self.conn_seq}"
        self.connections[path] = settings
        self.add(path, {NM + ".Settings.Connection": {}}, signal=False)
        return path

    def ssid_of(self, settings):
        return plain(settings.get("802-11-wireless", {}).get("ssid", b""))

    def write_state(self):
        d = os.environ.get("NETMOCK_STATE")
        if not d:
            return
        aps = [{"ssid": plain(self.get(p, NM + ".AccessPoint", "Ssid")),
                "signal": self.get(p, NM + ".AccessPoint", "Strength"),
                "secure": bool(self.get(p, NM + ".AccessPoint", "Flags"))} for p in self.aps]
        saved = [plain(s["connection"]["id"]) for s in self.connections.values()]
        with open(os.path.join(d, "nm.json.tmp"), "w") as f:
            json.dump({"aps": aps, "saved": saved, "active": self.active_ssid}, f)
        os.replace(os.path.join(d, "nm.json.tmp"), os.path.join(d, "nm.json"))

    async def get_devices(self, msg):
        return "ao", [[DEV, BASE + "/Devices/2"]]

    async def get_aps(self, msg):
        if msg.path != DEV:
            raise MockError("org.freedesktop.DBus.Error.UnknownObject", msg.path)
        return "ao", [self.aps]

    async def list_connections(self, msg):
        return "ao", [list(self.connections)]

    async def get_settings(self, msg):
        if msg.path not in self.connections:
            raise MockError("org.freedesktop.NetworkManager.Settings.Connection.Error", "unknown")
        return "a{sa{sv}}", [self.connections[msg.path]]

    async def _activate_later(self, ssid):
        await asyncio.sleep(0.5)
        self.active_ssid = ssid
        self.write_state()

    async def activate(self, msg):
        conn, dev, ap = msg.body
        if conn not in self.connections:
            raise MockError("org.freedesktop.NetworkManager.UnknownConnection", conn)
        asyncio.ensure_future(self._activate_later(self.ssid_of(self.connections[conn])))
        return "o", [BASE + "/ActiveConnection/1"]

    async def add_and_activate(self, msg):
        settings, dev, ap = msg.body
        if dev != DEV:
            raise MockError("org.freedesktop.NetworkManager.UnknownDevice", dev)
        path = self._new_connection(settings)
        asyncio.ensure_future(self._activate_later(self.ssid_of(settings)))
        return "oo", [path, BASE + "/ActiveConnection/1"]

    async def register(self, msg):
        self.agent = {"sender": msg.sender, "identifier": msg.body[0]}
        return "", []

    async def unregister(self, msg):
        self.agent = {}
        return "", []

    async def agent_info(self, msg):
        return "s", [json.dumps(self.agent)]

    def _conn_for(self, ssid, setting):
        if setting == "vpn":
            return {"connection": {"id": Variant("s", ssid), "type": Variant("s", "vpn")},
                    "vpn": {"service-type": Variant("s", "org.freedesktop.NetworkManager.openvpn"),
                            "data": Variant("a{ss}", {"username": "tanner"})}}
        sec = {"key-mgmt": Variant("s", "wpa-eap" if setting == "802-1x" else "wpa-psk")}
        conn = {"connection": {"id": Variant("s", ssid), "type": Variant("s", "802-11-wireless")},
                "802-11-wireless": {"ssid": Variant("ay", ssid.encode())},
                "802-11-wireless-security": sec}
        if setting == "802-1x":
            conn["802-1x"] = {"eap": Variant("as", ["peap"]), "identity": Variant("s", "tanner@school")}
        return conn

    async def ask_secrets(self, msg):
        ssid, setting, hints, flags = msg.body
        if not self.agent:
            raise MockError("org.freedesktop.NetworkManager.AgentManager.NoSecrets", "no agent registered")
        ok, body = await self.call(self.agent["sender"], "/org/freedesktop/NetworkManager/SecretAgent",
                                   NM + ".SecretAgent", "GetSecrets", "a{sa{sv}}osasu",
                                   [self._conn_for(ssid, setting), BASE + "/Settings/99", setting, hints, flags])
        return "s", [json.dumps({"ok": True, "secrets": plain(body[0])} if ok else {"ok": False, "error": body[0]})]

    async def cancel_secrets(self, msg):
        ssid, setting = msg.body
        if self.agent:
            await self.call(self.agent["sender"], "/org/freedesktop/NetworkManager/SecretAgent",
                            NM + ".SecretAgent", "CancelGetSecrets", "os", [BASE + "/Settings/99", setting])
        return "", []


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--ready")
    a = ap.parse_args()
    asyncio.run(NetworkManager().run(a.ready))
