#!/usr/bin/env python3
"""Mock NetworkManager for Shelf's tests and harness shots (private bus only, see netmock.py).

One Wi-Fi device (wlan0) with a few access points, saved connections, AddAndActivateConnection /
ActivateConnection, and the AgentManager that secret agents register with. org.shelf.NetMock (path /org/shelf/NetMock)
lets a test act as NetworkManager asking the registered agent for a secret:
  AskSecrets(s ssid, s setting, as hints, u flags) -> s   JSON {"ok": bool, "secrets"|"error": ...}
  CancelSecrets(s ssid, s setting)
  Agent() -> s  the registered agent's {"sender", "identifier"} or {}
A new network whose psk is WRONG_PSK ("wrongpass") and the saved network "Old Home" (its stored password no longer
fits) go to NEED_AUTH like the real daemon: the registered agent is asked (REQUEST_NEW); its answer, if it isn't
WRONG_PSK, connects, and a refusal / no agent fails the activation.
State for the fake nmcli (harness) is written to $NETMOCK_STATE/nm.json when NETMOCK_STATE is set.
NETMOCK_NO_WIFI=1: a computer without Wi-Fi hardware.
VPNs: Settings.AddConnection takes any; NETMOCK_VPN=1 starts with "Home" (WireGuard), "School" (OpenVPN, asks the agent for its password,
"rightpass" is the right one) and "Dead End" (nobody answers).
Usage: mock-nm.py [--ready FILE]
"""
import argparse
import asyncio
import json
import os

from dbus_next import Message, Variant

from netmock import Mock, MockError, plain

NM = "org.freedesktop.NetworkManager"
BASE = "/org/freedesktop/NetworkManager"
DEV = BASE + "/Devices/1"
AGENT_PATH = "/org/freedesktop/NetworkManager/SecretAgent"

# ssid, strength, Flags, WpaFlags, RsnFlags (NM80211Ap*): WPA2-PSK, WPA3-SAE, open, enterprise, WEP
APS = [
    ("Birchwood", 82, 1, 0, 0x188),
    ("Birchwood-5G", 64, 1, 0, 0x488),
    ("Cafe Guest", 55, 0, 0, 0),
    ("Studio", 52, 1, 0, 0x188),
    ("Campus", 40, 1, 0, 0x288),
    ("Old Router", 30, 1, 0, 0),
]
if os.environ.get("NETMOCK_LONG"):   # the longest a network's name may be, and two that read from the right
    APS += [("The-Longest-Name-A-Network-Has-32", 77, 1, 0, 0x188), ("\u0634\u0628\u0643\u0629 \u0627\u0644\u0628\u064a\u062a", 71, 1, 0, 0x188), ("\u05e8\u05e9\u05ea \u05e9\u05dc \u05d3\u05e0\u05d4 5G", 60, 0, 0, 0)]
SAVED = {"Home": ("wpa-psk", 0), "Old Home": ("wpa-psk", 0)}   # saved profiles whose APs are "in range" as well
FAR = {"Cabin": ("wpa-psk", 0)}   # saved, not in range
WRONG_PSK = "wrongpass"
ACTIVE = NM + ".Connection.Active"


class NetworkManager(Mock):
    def __init__(self):
        super().__init__(NM)
        self.om_root = "/org/freedesktop"
        self.agent = {}
        self.active_ssid = ""
        self.active_path = ""
        self.conn_seq = 0
        self.active_seq = 0
        self.asking = None    # connection path the agent is being asked about
        self.add(BASE, {NM: {"WirelessEnabled": ("b", True), "Version": ("s", "1.58.1-mock")}}, signal=False)
        self.add(DEV, {NM + ".Device": {"DeviceType": ("u", 1 if os.environ.get("NETMOCK_NO_WIFI") else 2), "Interface": ("s", "wlan0"), "State": ("u", 30),
                                         "ActiveConnection": ("o", "/"), "Ip4Config": ("o", "/"),
                                         "HwAddress": ("s", "02:00:5E:10:00:01")},
                       NM + ".Device.Wireless": {"ActiveAccessPoint": ("o", "/"), "Bitrate": ("u", 0)}}, signal=False)
        self.add(BASE + "/IP4Config/1", {NM + ".IP4Config": {
            "AddressData": ("aa{sv}", [{"address": Variant("s", "192.168.1.42"), "prefix": Variant("u", 24)}]),
            "Gateway": ("s", "192.168.1.1"),
            "NameserverData": ("aa{sv}", [{"address": Variant("s", "192.168.1.1")},
                                          {"address": Variant("s", "9.9.9.9")}])}}, signal=False)
        self.add(BASE + "/Devices/2", {NM + ".Device": {"DeviceType": ("u", 1), "Interface": ("s", "eth0")}},
                 signal=False)
        self.aps = []
        for i, (ssid, strength, f, w, r) in enumerate(APS + [("Home", 70, 1, 0, 0x188), ("Old Home", 48, 1, 0, 0x188)]):
            path = f"{BASE}/AccessPoint/{i + 1}"
            self.aps.append(path)
            self.add(path, {NM + ".AccessPoint": {"Ssid": ("ay", ssid.encode()), "Strength": ("y", strength), "Frequency": ("u", 5180),
                                                  "Flags": ("u", f), "WpaFlags": ("u", w), "RsnFlags": ("u", r)}},
                     signal=False)
        self.connections = {}
        for ssid, (km, _) in {**SAVED, **FAR}.items():
            self._new_connection({"connection": {"id": Variant("s", ssid), "type": Variant("s", "802-11-wireless")},
                                  "802-11-wireless": {"ssid": Variant("ay", ssid.encode())},
                                  "802-11-wireless-security": {"key-mgmt": Variant("s", km)}})
        # as NetworkManager saved it while the adapter was in another port; with an address of its own, which has to survive
        moved = next(s for s in self.connections.values() if self.ssid_of(s) == "Home")
        moved["connection"]["interface-name"] = Variant("s", "wlp9u9")
        moved["ipv4"] = {"method": Variant("s", "manual"), "addresses": Variant("aau", [[1, 24, 2]]),
                         "address-data": Variant("aa{sv}", [{"address": Variant("s", "10.0.0.5"), "prefix": Variant("u", 24)}])}
        self.vpns = {}   # active path -> connection
        self.objects[BASE][NM]["ActiveConnections"] = ("ao", [])
        if os.environ.get("NETMOCK_VPN"):
            wg = {"private-key-flags": Variant("u", 0)}
            self._new_connection({"connection": {"id": Variant("s", "Home"), "type": Variant("s", "wireguard")}, "wireguard": wg})
            for name in ("School", "Dead End") + (("The company network of the office in Lower Saxony, second floor, behind the kitchen", "\u05e8\u05e9\u05ea \u05d4\u05de\u05e9\u05e8\u05d3") if os.environ.get("NETMOCK_LONG") else ()):
                self._new_connection({"connection": {"id": Variant("s", name), "type": Variant("s", "vpn")},
                                      "vpn": {"service-type": Variant("s", NM + ".openvpn"), "data": Variant("a{ss}", {"username": "taylor"})}})
        self.method(NM, "DeactivateConnection", self.deactivate)
        self.method(NM + ".Settings", "AddConnection", self.add_connection)
        self.method(NM, "GetDevices", self.get_devices)
        self.method(NM, "GetAllDevices", self.get_devices)
        self.method(NM, "ActivateConnection", self.activate)
        self.method(NM, "AddAndActivateConnection", self.add_and_activate)
        self.method(NM + ".Device.Wireless", "GetAllAccessPoints", self.get_aps)
        self.method(NM + ".Device.Wireless", "GetAccessPoints", self.get_aps)
        self.method(NM + ".Device.Wireless", "RequestScan", self.request_scan)
        self.method(NM + ".Device", "Disconnect", self.disconnect)
        self.method(NM, "Set:WirelessEnabled", self.wireless_enabled)
        self.method(NM + ".Settings", "ListConnections", self.list_connections)
        self.method(NM + ".Settings.Connection", "GetSettings", self.get_settings)
        self.method(NM + ".Settings.Connection", "Update", self.update_connection)
        self.method(NM + ".Settings.Connection", "Delete", self.delete_connection)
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
        self.add(path, {NM + ".Settings.Connection": {}})
        return path

    def ssid_of(self, settings):
        return plain(settings.get("802-11-wireless", {}).get("ssid", b""))

    def write_state(self):
        d = os.environ.get("NETMOCK_STATE")
        if not d:
            return
        aps = [{"ssid": plain(self.get(p, NM + ".AccessPoint", "Ssid")),
                "signal": self.get(p, NM + ".AccessPoint", "Strength"),
                "secure": bool(self.get(p, NM + ".AccessPoint", "Flags")),
                "enterprise": bool(self.get(p, NM + ".AccessPoint", "RsnFlags") & 0x200)} for p in self.aps]
        saved = [plain(s["connection"]["id"]) for s in self.connections.values()]
        with open(os.path.join(d, "nm.json.tmp"), "w") as f:
            json.dump({"aps": aps, "saved": saved, "active": self.active_ssid,
                       "enabled": self.get(BASE, NM, "WirelessEnabled")}, f)
        os.replace(os.path.join(d, "nm.json.tmp"), os.path.join(d, "nm.json"))

    async def get_devices(self, msg):
        return "ao", [[DEV, BASE + "/Devices/2"]]

    async def get_aps(self, msg):
        if msg.path != DEV:
            raise MockError("org.freedesktop.DBus.Error.UnknownObject", msg.path)
        return "ao", [self.aps]

    async def request_scan(self, msg):
        return "", []

    def go_down(self):
        self.active_ssid = ""
        self.remove(self.active_path)
        self.active_path = ""
        for iface, prop in ((".Device", "ActiveConnection"), (".Device", "Ip4Config"),
                            (".Device.Wireless", "ActiveAccessPoint")):
            self.set(DEV, NM + iface, prop, "/")
        self.device_state(30)
        self.write_state()

    async def disconnect(self, msg):
        if not self.active_path:
            raise MockError(NM + ".Device.NotActive", "This device is not active")
        self.go_down()
        return "", []

    async def wireless_enabled(self, msg):
        if self.active_path and not self.get(BASE, NM, "WirelessEnabled"):
            self.go_down()
        self.write_state()

    async def list_connections(self, msg):
        return "ao", [list(self.connections)]

    async def get_settings(self, msg):
        if msg.path not in self.connections:
            raise MockError("org.freedesktop.NetworkManager.Settings.Connection.Error", "unknown")
        return "a{sa{sv}}", [self.connections[msg.path]]

    async def update_connection(self, msg):
        self.connections[msg.path] = msg.body[0]
        return "", []

    def device_state(self, new, reason=0):
        old = self.get(DEV, NM + ".Device", "State")
        self.set(DEV, NM + ".Device", "State", new)
        self.bus.send(Message.new_signal(DEV, NM + ".Device", "StateChanged", "uuu", [new, old, reason]))

    def start_activation(self, conn):
        self.active_seq += 1
        active = f"{BASE}/ActiveConnection/{self.active_seq}"
        self.add(active, {ACTIVE: {"State": ("u", 1), "Connection": ("o", conn)}}, signal=False)
        self.set(DEV, NM + ".Device", "ActiveConnection", active)
        asyncio.ensure_future(self._activate_later(conn, active))
        return active

    async def _activate_later(self, conn, active):
        self.device_state(50)
        await asyncio.sleep(float(os.environ.get("NETMOCK_JOIN_SECONDS", "0.5")))
        settings = self.connections.get(conn, {})
        ssid = self.ssid_of(settings)
        psk = plain(settings.get("802-11-wireless-security", {}).get("psk", "")) \
            or plain(settings.get("802-1x", {}).get("password", ""))
        setting = "802-1x" if "802-1x" in settings else "802-11-wireless-security"
        key = "password" if setting == "802-1x" else "psk"
        if psk == WRONG_PSK or ssid == "Old Home":
            self.device_state(60, 8)   # NEED_AUTH, supplicant disconnected
            ok = False
            if self.agent:
                self.asking = conn
                ok, body = await self.call(self.agent["sender"], AGENT_PATH, NM + ".SecretAgent", "GetSecrets",
                                           "a{sa{sv}}osasu", [settings, conn, setting, [], 3])
                self.asking = None
                ok = ok and plain(body[0])[setting][key] != WRONG_PSK
            if not ok or conn not in self.connections:
                self.device_state(120, 7)   # FAILED, no secrets
                self.objects.pop(active, None)
                self.device_state(30)
                return
        if conn not in self.connections:
            self.objects.pop(active, None)
            return
        self.active_ssid = ssid
        self.active_path = active
        self.set(DEV, NM + ".Device", "Ip4Config", BASE + "/IP4Config/1")
        self.set(DEV, NM + ".Device.Wireless", "Bitrate", 866000)
        for p in self.aps:
            if plain(self.get(p, NM + ".AccessPoint", "Ssid")) == ssid:
                self.set(DEV, NM + ".Device.Wireless", "ActiveAccessPoint", p)
        self.device_state(100)
        self.set(active, ACTIVE, "State", 2)
        self.write_state()

    async def delete_connection(self, msg):
        if msg.path not in self.connections:
            raise MockError("org.freedesktop.NetworkManager.Settings.InvalidConnection", msg.path)
        gone = self.connections.pop(msg.path)
        self.remove(msg.path)
        for active in [a for a, c in self.vpns.items() if c == msg.path]:
            self.vpn_state(active, 4, 11)
        self.bus.send(Message.new_signal(BASE + "/Settings", NM + ".Settings", "ConnectionRemoved", "o", [msg.path]))
        if self.active_path and self.active_ssid == self.ssid_of(gone):
            self.go_down()
        self.write_state()
        if self.asking == msg.path and self.agent:
            await self.call(self.agent["sender"], AGENT_PATH, NM + ".SecretAgent", "CancelGetSecrets", "os",
                            [msg.path, "802-1x" if "802-1x" in gone else "802-11-wireless-security"])
        return "", []

    # ---- VPN
    def vpn_state(self, active, state, reason):
        self.bus.send(Message.new_signal(active, ACTIVE, "StateChanged", "uu", [state, reason]))
        if state == 4:
            self.vpns.pop(active, None)
            self.remove(active)
            self.set(BASE, NM, "ActiveConnections", list(self.vpns))
        else:
            self.set(active, ACTIVE, "State", state)

    def start_vpn(self, conn):
        self.active_seq += 1
        active = f"{BASE}/ActiveConnection/{self.active_seq}"
        self.vpns[active] = conn
        self.add(active, {ACTIVE: {"State": ("u", 1), "Connection": ("o", conn), "Vpn": ("b", True)}}, signal=False)
        self.set(BASE, NM, "ActiveConnections", list(self.vpns))
        asyncio.ensure_future(self._vpn_later(conn, active))
        return active

    async def _vpn_later(self, conn, active):
        await asyncio.sleep(float(os.environ.get("NETMOCK_JOIN_SECONDS", "0.3")))
        settings = self.connections.get(conn, {})
        if plain(settings["connection"]["id"]) == "Dead End":
            return self.vpn_state(active, 4, 6)
        if plain(settings["connection"]["type"]) == "vpn":
            ok, body = False, None
            if self.agent:
                ok, body = await self.call(self.agent["sender"], AGENT_PATH, NM + ".SecretAgent", "GetSecrets", "a{sa{sv}}osasu",
                                           [settings, conn, "vpn", ["password"], 5])
            if not ok:
                return self.vpn_state(active, 4, 9)
            if plain(body[0])["vpn"]["secrets"]["password"] != "rightpass":
                return self.vpn_state(active, 4, 10)
        if active in self.vpns:
            self.vpn_state(active, 2, 1)

    async def deactivate(self, msg):
        if msg.body[0] not in self.vpns:
            raise MockError(NM + ".ConnectionNotActive", "not active")
        self.vpn_state(msg.body[0], 4, 2)
        return "", []

    async def add_connection(self, msg):
        s = msg.body[0]
        if plain(s["connection"]["id"]) == "refused":
            raise MockError(NM + ".Settings.Connection.InvalidProperty", "bad private-key " + plain(s["wireguard"].get("private-key", "")))
        path = self._new_connection(s)
        self.bus.send(Message.new_signal(BASE + "/Settings", NM + ".Settings", "NewConnection", "o", [path]))
        return "o", [path]

    async def activate(self, msg):
        conn, dev, ap = msg.body
        if conn not in self.connections:
            raise MockError("org.freedesktop.NetworkManager.UnknownConnection", conn)
        if plain(self.connections[conn]["connection"]["type"]) in ("vpn", "wireguard"):
            return "o", [self.start_vpn(conn)]
        tied = plain(self.connections[conn]["connection"].get("interface-name", ""))
        if tied not in ("", "wlan0"):
            raise MockError("org.freedesktop.NetworkManager.UnknownConnection", "profile is not compatible with device (mismatching interface name)")
        return "o", [self.start_activation(conn)]

    async def add_and_activate(self, msg):
        settings, dev, ap = msg.body
        if dev != DEV:
            raise MockError("org.freedesktop.NetworkManager.UnknownDevice", dev)
        settings["connection"]["interface-name"] = Variant("s", "wlan0")   # as the real one does
        path = self._new_connection(settings)
        return "oo", [path, self.start_activation(path)]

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
                            "data": Variant("a{ss}", {"username": "taylor"})}}
        sec = {"key-mgmt": Variant("s", "wpa-eap" if setting == "802-1x" else "wpa-psk")}
        conn = {"connection": {"id": Variant("s", ssid), "type": Variant("s", "802-11-wireless")},
                "802-11-wireless": {"ssid": Variant("ay", ssid.encode())},
                "802-11-wireless-security": sec}
        if setting == "802-1x":
            conn["802-1x"] = {"eap": Variant("as", ["peap"]), "identity": Variant("s", "taylor@school")}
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
