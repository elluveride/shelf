#!/usr/bin/env python3
"""Fake MPRIS media player for tests and harness screenshots (never touches a real session by itself: run it inside
dbus-run-session / the nested harness bus).

  fake-mpris.py --name fake1 [--identity "Music"] [--status Playing|Paused] [--art /path.png]
                [--track "Title|Artist|Album" ...]

Owns org.mpris.MediaPlayer2.<name> and serves /org/mpris/MediaPlayer2 (org.mpris.MediaPlayer2 +
org.mpris.MediaPlayer2.Player). PlayPause/Play/Pause/Next/Previous change the state and emit PropertiesChanged;
SetPosition/Seek/Position count like a real player. Every method call is also printed to stdout as "CALL <Method> [args]" (flushed) so tests can assert on it.
--profile /x/shelf-music also owns org.mozilla.zen.<base64 of it>, as Zen does. --art may be given once per track ("" = none).
--live: no length. Lines on stdin: "status Playing", "track 1", "prop CanGoNext false", "art 0 /new.png" (announced);
"flood 5000": so many song changes at once; "big 1000000": a title and an artist list that long; "rate inf".
"""
import argparse
import base64
import re
import sys
import time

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
    <method name="Seek"><arg name="Offset" type="x" direction="in"/></method>
    <method name="SetPosition"><arg name="TrackId" type="o" direction="in"/><arg name="Position" type="x" direction="in"/></method>
    <signal name="Seeked"><arg name="Position" type="x"/></signal>
    <property name="Position" type="x" access="read"/>
    <property name="CanSeek" type="b" access="read"/>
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
    ap.add_argument("--art", action="append", default=[])
    ap.add_argument("--profile", default="")
    ap.add_argument("--live", action="store_true")
    ap.add_argument("--zen-trackid", action="store_true", help="the same track id for every song")
    ap.add_argument("--track", action="append", default=[])
    a = ap.parse_args()
    tracks = [t.split("|") + ["", "", ""] for t in (a.track or ["Track One|Artist One|Album", "Track Two|Artist Two|Album"])]
    st = {"i": 0, "status": a.status, "pos": 0, "at": time.monotonic()}
    flags = {"CanGoNext": True, "CanGoPrevious": True, "CanPlay": True, "CanPause": True, "CanControl": True, "CanSeek": not a.live}
    loop = GLib.MainLoop()
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    conn = Gio.bus_get_sync(Gio.BusType.SESSION, None)

    def position():
        return st["pos"] + (int((time.monotonic() - st["at"]) * 1e6) if st["status"] == "Playing" else 0)

    def rebase(to):
        st["pos"], st["at"] = max(0, to), time.monotonic()

    def metadata():
        t = tracks[st["i"]]
        md = {
            "mpris:trackid": GLib.Variant("o", "/org/mpris/MediaPlayer2/firefox" if a.zen_trackid else "/org/shelf/fake/track/%d" % st["i"]),
            "xesam:title": GLib.Variant("s", t[0]),
            "xesam:artist": GLib.Variant("as", [t[1]] if t[1] else []),
            "xesam:album": GLib.Variant("s", t[2]),
        }
        if not a.live:
            md["mpris:length"] = GLib.Variant("x", 200_000_000)
        art = a.art[min(st["i"], len(a.art) - 1)] if a.art else ""
        if art:
            md["mpris:artUrl"] = GLib.Variant("s", art if "://" in art or art.startswith(("data:", "javascript:")) else "file://" + art)
        if st.get("big"):
            md["xesam:title"] = GLib.Variant("s", "x" * st["big"])
            md["xesam:artist"] = GLib.Variant("as", ["y"] * (st["big"] // 10))
        return md

    def props(iface):
        if iface == ROOT:
            return {"Identity": GLib.Variant("s", a.identity), "DesktopEntry": GLib.Variant("s", a.desktop),
                    "CanRaise": GLib.Variant("b", True), "CanQuit": GLib.Variant("b", True),
                    "HasTrackList": GLib.Variant("b", False), "SupportedUriSchemes": GLib.Variant("as", []),
                    "SupportedMimeTypes": GLib.Variant("as", [])}
        return {"PlaybackStatus": GLib.Variant("s", st["status"]), "Metadata": GLib.Variant("a{sv}", metadata()),
                "Position": GLib.Variant("x", position()), **{k: GLib.Variant("b", v) for k, v in flags.items()}}

    def changed(names):
        p = props(PLAYER)
        conn.emit_signal(None, PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                         GLib.Variant("(sa{sv}as)", (PLAYER, {n: p[n] for n in names}, [])))

    def method(conn_, sender, path, iface, name, params, inv):
        print(" ".join(["CALL " + name, *map(str, params.unpack())]), flush=True)
        inv.return_value(None)
        if name == "PlayPause":
            rebase(position())
            st["status"] = "Paused" if st["status"] == "Playing" else "Playing"
            changed(["PlaybackStatus"])
        elif name in ("Play", "Pause", "Stop"):
            rebase(position())
            st["status"] = {"Play": "Playing", "Pause": "Paused", "Stop": "Stopped"}[name]
            changed(["PlaybackStatus"])
        elif name in ("Next", "Previous"):
            st["i"] = (st["i"] + (1 if name == "Next" else -1)) % len(tracks)
            rebase(0)
            changed(["Metadata"])
        elif name in ("Seek", "SetPosition"):
            rebase(position() + params.unpack()[0] if name == "Seek" else params.unpack()[1])
            conn.emit_signal(None, PATH, PLAYER, "Seeked", GLib.Variant("(x)", (position(),)))
        elif name == "Quit":
            GLib.idle_add(loop.quit)

    def get_prop(conn_, sender, path, iface, name):
        return props(iface)[name]

    def told(channel, _cond):
        line = channel.readline().decode()
        if not line:
            return False
        w = line.split()
        if w[0] == "status":
            rebase(position())
            st["status"] = w[1]
            changed(["PlaybackStatus"])
        elif w[0] == "track":
            st["i"] = int(w[1])
            rebase(0)
            changed(["Metadata"])
        elif w[0] == "prop":
            flags[w[1]] = w[2] == "true"
            changed([w[1]])
        elif w[0] == "flood":
            for n in range(int(w[1])):
                tracks[st["i"]][0] = "Flood %d" % (n + 1)
                changed(["Metadata"])
                conn.emit_signal(None, PATH, PLAYER, "Seeked", GLib.Variant("(x)", (n * 1000,)))
        elif w[0] == "big":
            st["big"] = int(w[1])
            changed(["Metadata"])
        elif w[0] == "rate":
            conn.emit_signal(None, PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                             GLib.Variant("(sa{sv}as)", (PLAYER, {"Rate": GLib.Variant("d", float(w[1]))}, [])))
        elif w[0] == "art":
            a.art[int(w[1])] = w[2] if len(w) > 2 else ""
            changed(["Metadata"])
        return True

    # unbuffered: of two lines that come together the second would wait in Python's buffer, unseen by GLib
    GLib.io_add_watch(open(0, "rb", buffering=0), GLib.IO_IN | GLib.IO_HUP, told)
    if a.profile:
        Gio.bus_own_name_on_connection(conn, "org.mozilla.zen." + re.sub("[+/=]", "_", base64.b64encode(a.profile.encode()).decode()),
                                       Gio.BusNameOwnerFlags.NONE, None, None)

    for iface in node.interfaces:
        conn.register_object(PATH, iface, method, get_prop, None)

    def acquired(*_):
        print("READY", flush=True)

    Gio.bus_own_name_on_connection(conn, ROOT + "." + a.name, Gio.BusNameOwnerFlags.NONE, acquired, lambda *_: loop.quit())
    loop.run()


if __name__ == "__main__":
    sys.exit(main())
