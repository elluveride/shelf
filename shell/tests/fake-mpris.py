#!/usr/bin/env python3
"""Fake MPRIS media player for tests and harness screenshots (never touches a real session by itself: run it inside
dbus-run-session / the nested harness bus).

  fake-mpris.py --name fake1 [--identity "Music"] [--status Playing|Paused] [--art /path.png]
                [--track "Title|Artist|Album" ...]

Owns org.mpris.MediaPlayer2.<name> and serves /org/mpris/MediaPlayer2 (org.mpris.MediaPlayer2 +
org.mpris.MediaPlayer2.Player). PlayPause/Play/Pause/Next/Previous change the state and emit PropertiesChanged;
every method call is also printed to stdout as "CALL <Method>" (flushed) so tests can assert on it.
"""
import argparse
import sys

from gi.repository import Gio, GLib

XML = """
<node>
  <interface name="org.mpris.MediaPlayer2">
    <method name="Raise"/>
    <method name="Quit"/>
    <property name="Identity" type="s" access="read"/>
    <property name="DesktopEntry" type="s" access="read"/>
    <property name="CanRaise" type="b" access="read"/>
    <property name="CanQuit" type="b" access="read"/>
    <property name="HasTrackList" type="b" access="read"/>
    <property name="SupportedUriSchemes" type="as" access="read"/>
    <property name="SupportedMimeTypes" type="as" access="read"/>
  </interface>
  <interface name="org.mpris.MediaPlayer2.Player">
    <method name="PlayPause"/>
    <method name="Play"/>
    <method name="Pause"/>
    <method name="Stop"/>
    <method name="Next"/>
    <method name="Previous"/>
    <property name="PlaybackStatus" type="s" access="read"/>
    <property name="Metadata" type="a{sv}" access="read"/>
    <property name="CanGoNext" type="b" access="read"/>
    <property name="CanGoPrevious" type="b" access="read"/>
    <property name="CanPlay" type="b" access="read"/>
    <property name="CanPause" type="b" access="read"/>
    <property name="CanControl" type="b" access="read"/>
  </interface>
</node>
"""
PATH = "/org/mpris/MediaPlayer2"
ROOT = "org.mpris.MediaPlayer2"
PLAYER = "org.mpris.MediaPlayer2.Player"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="fake")
    ap.add_argument("--identity", default="Fake Player")
    ap.add_argument("--desktop", default="")
    ap.add_argument("--status", default="Playing")
    ap.add_argument("--art", default="")
    ap.add_argument("--track", action="append", default=[])
    a = ap.parse_args()
    tracks = [t.split("|") + ["", "", ""] for t in (a.track or ["Track One|Artist One|Album", "Track Two|Artist Two|Album"])]
    st = {"i": 0, "status": a.status}
    loop = GLib.MainLoop()
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    conn = Gio.bus_get_sync(Gio.BusType.SESSION, None)

    def metadata():
        t = tracks[st["i"]]
        md = {
            "mpris:trackid": GLib.Variant("o", "/org/shelf/fake/track/%d" % st["i"]),
            "xesam:title": GLib.Variant("s", t[0]),
            "xesam:artist": GLib.Variant("as", [t[1]] if t[1] else []),
            "xesam:album": GLib.Variant("s", t[2]),
            "mpris:length": GLib.Variant("x", 200_000_000),
        }
        if a.art:
            md["mpris:artUrl"] = GLib.Variant("s", "file://" + a.art)
        return md

    def props(iface):
        if iface == ROOT:
            return {"Identity": GLib.Variant("s", a.identity), "DesktopEntry": GLib.Variant("s", a.desktop),
                    "CanRaise": GLib.Variant("b", True), "CanQuit": GLib.Variant("b", True),
                    "HasTrackList": GLib.Variant("b", False), "SupportedUriSchemes": GLib.Variant("as", []),
                    "SupportedMimeTypes": GLib.Variant("as", [])}
        return {"PlaybackStatus": GLib.Variant("s", st["status"]), "Metadata": GLib.Variant("a{sv}", metadata()),
                "CanGoNext": GLib.Variant("b", True), "CanGoPrevious": GLib.Variant("b", True),
                "CanPlay": GLib.Variant("b", True), "CanPause": GLib.Variant("b", True),
                "CanControl": GLib.Variant("b", True)}

    def changed(names):
        p = props(PLAYER)
        conn.emit_signal(None, PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                         GLib.Variant("(sa{sv}as)", (PLAYER, {n: p[n] for n in names}, [])))

    def method(conn_, sender, path, iface, name, params, inv):
        print("CALL " + name, flush=True)
        if name == "PlayPause":
            st["status"] = "Paused" if st["status"] == "Playing" else "Playing"
            changed(["PlaybackStatus"])
        elif name in ("Play", "Pause", "Stop"):
            st["status"] = {"Play": "Playing", "Pause": "Paused", "Stop": "Stopped"}[name]
            changed(["PlaybackStatus"])
        elif name in ("Next", "Previous"):
            st["i"] = (st["i"] + (1 if name == "Next" else -1)) % len(tracks)
            changed(["Metadata"])
        elif name == "Quit":
            GLib.idle_add(loop.quit)
        inv.return_value(None)

    def get_prop(conn_, sender, path, iface, name):
        return props(iface)[name]

    for iface in node.interfaces:
        conn.register_object(PATH, iface, method, get_prop, None)

    def acquired(*_):
        print("READY", flush=True)

    Gio.bus_own_name_on_connection(conn, ROOT + "." + a.name, Gio.BusNameOwnerFlags.NONE, acquired, lambda *_: loop.quit())
    loop.run()


if __name__ == "__main__":
    sys.exit(main())
