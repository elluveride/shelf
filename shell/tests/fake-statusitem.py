#!/usr/bin/env python3
"""Fake StatusNotifierWatcher and/or tray app for tests and harness screenshots. Run it on a private bus only.

  fake-statusitem.py [--watcher] [--item NAME[:light|colour|none|broken|late]]... [--badge DESKTOP_ID:COUNT[:PROGRESS]]

--watcher owns org.kde.StatusNotifierWatcher (kded6's job in a session). Each --item is a StatusNotifierItem with a
drawn pixmap and a small DBusMenu ("Open NAME", a separator, "Quit"). A "late" item has no menu object
until SetStatus is called with "menu-on" ("menu-off" takes it away, "burst" sends ten LayoutUpdated). Calls print as "CALL <item> <what>"; "READY" once
everything is registered.
"""
import argparse
import math
import sys

from gi.repository import Gio, GLib

WATCHER = """<node><interface name="org.kde.StatusNotifierWatcher">
<method name="RegisterStatusNotifierItem"><arg type="s" direction="in"/></method>
<method name="RegisterStatusNotifierHost"><arg type="s" direction="in"/></method>
<property name="RegisteredStatusNotifierItems" type="as" access="read"/>
<property name="IsStatusNotifierHostRegistered" type="b" access="read"/>
<property name="ProtocolVersion" type="i" access="read"/>
<signal name="StatusNotifierItemRegistered"><arg type="s"/></signal>
<signal name="StatusNotifierItemUnregistered"><arg type="s"/></signal>
</interface></node>"""
ITEM = """<node><interface name="org.kde.StatusNotifierItem">
<property name="Id" type="s" access="read"/><property name="Title" type="s" access="read"/>
<property name="Status" type="s" access="read"/><property name="IconName" type="s" access="read"/>
<property name="IconPixmap" type="a(iiay)" access="read"/><property name="Menu" type="o" access="read"/>
<property name="ItemIsMenu" type="b" access="read"/>
<method name="Activate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
<method name="SecondaryActivate"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>
<method name="Scroll"><arg type="i" direction="in"/><arg type="s" direction="in"/></method>
<method name="SetStatus"><arg type="s" direction="in"/></method>
<signal name="NewStatus"><arg type="s"/></signal>
</interface></node>"""
MENU = """<node><interface name="com.canonical.dbusmenu">
<method name="GetLayout"><arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="as" direction="in"/>
<arg type="u" direction="out"/><arg type="(ia{sv}av)" direction="out"/></method>
<method name="AboutToShow"><arg type="i" direction="in"/><arg type="b" direction="out"/></method>
<method name="Event"><arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="in"/><arg type="u" direction="in"/></method>
</interface></node>"""

bus = Gio.bus_get_sync(Gio.BusType.SESSION)


def say(*a):
    print(*a, flush=True)


def pixmap(kind, size=32):
    """A ring (one colour) or a two-colour disc, ARGB32 in network byte order."""
    data = bytearray()
    for y in range(size):
        for x in range(size):
            d = math.hypot(x - size / 2 + .5, y - size / 2 + .5)
            if kind == "colour":
                on = d < size * .47
                rgb = (250, 250, 250) if abs(x - size / 2) < size * .16 else (88, 101, 242)
            else:
                on = size * .24 < d < size * .46
                rgb = (240, 240, 240)
            data += bytes((255 if on else 0, *rgb))
    return (size, size, bytes(data))


def export(path, xml, call, props=None):
    info = Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0]
    return bus.register_object(path, info, call, (lambda c, s, p, i, name: props()[name]) if props else None, None)


class Item:
    def __init__(self, spec, n):
        self.name, _, kind = spec.partition(":")
        self.kind, self.status = kind or "light", "Active"
        self.path, self.menu = f"/item{n}", f"/menu{n}"
        # broken: the pictures have another type than the protocol says
        export(self.path, ITEM.replace("a(iiay)", "a(s)") if kind == "broken" else ITEM, self.call, self.props)
        self.menu_id = 0 if kind == "late" else export(self.menu, MENU, self.menu_call)

    def props(self):
        art = [] if self.kind == "none" else [pixmap(self.kind)]
        return {"Id": GLib.Variant("s", self.name.lower()), "Title": GLib.Variant("s", self.name),
                "Status": GLib.Variant("s", self.status), "IconName": GLib.Variant("s", ""),
                "IconPixmap": GLib.Variant("a(s)", [("x",)]) if self.kind == "broken" else GLib.Variant("a(iiay)", art), "Menu": GLib.Variant("o", self.menu),
                "ItemIsMenu": GLib.Variant("b", False)}

    def call(self, _c, _s, _p, _i, method, args, inv):
        what = args.unpack()[0] if method == "SetStatus" else ""
        if what == "menu-on":
            self.menu_id = self.menu_id or export(self.menu, MENU, self.menu_call)
        elif what == "menu-off":
            bus.unregister_object(self.menu_id)
            self.menu_id = 0
        elif what == "burst":
            for n in range(10):
                bus.emit_signal(None, self.menu, "com.canonical.dbusmenu", "LayoutUpdated", GLib.Variant("(ui)", (n, 0)))
        elif what:
            self.status = args.unpack()[0]
            bus.emit_signal(None, self.path, "org.kde.StatusNotifierItem", "NewStatus", GLib.Variant("(s)", (self.status,)))
        say("CALL", self.name, method)
        inv.return_value(None)

    def menu_call(self, _c, _s, _p, _i, method, args, inv):
        if method == "GetLayout":
            def node(i, **p):
                return GLib.Variant("(ia{sv}av)", (i, p, []))
            kids = [node(1, label=GLib.Variant("s", f"_Open {self.name}")), node(2, type=GLib.Variant("s", "separator")),
                    node(3, label=GLib.Variant("s", "Quit"))]
            inv.return_value(GLib.Variant("(u(ia{sv}av))", (1, (0, {}, kids))))
        elif method == "AboutToShow":
            inv.return_value(GLib.Variant("(b)", (False,)))
        else:
            say("CALL", self.name, "menu", args.unpack()[0], args.unpack()[1])
            inv.return_value(None)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--watcher", action="store_true")
    ap.add_argument("--item", action="append", default=[])
    ap.add_argument("--badge", action="append", default=[])
    a = ap.parse_args()
    items = [Item(s, n) for n, s in enumerate(a.item)]
    listed = [bus.get_unique_name() + i.path for i in items]
    if a.watcher:
        def call(_c, _s, _p, _i, method, args, inv):
            say("CALL watcher", method)
            inv.return_value(None)
        export("/StatusNotifierWatcher", WATCHER, call, lambda: {
            "RegisteredStatusNotifierItems": GLib.Variant("as", listed),
            "IsStatusNotifierHostRegistered": GLib.Variant("b", True), "ProtocolVersion": GLib.Variant("i", 0)})
        Gio.bus_own_name_on_connection(bus, "org.kde.StatusNotifierWatcher", Gio.BusNameOwnerFlags.NONE, None, None)

    def badges():
        for b in a.badge:
            app, count, *rest = b.split(":")
            p = {"count": GLib.Variant("x", int(count)), "count-visible": GLib.Variant("b", int(count) > 0)}
            if rest:
                p |= {"progress": GLib.Variant("d", float(rest[0])), "progress-visible": GLib.Variant("b", True)}
            bus.emit_signal(None, "/unity", "com.canonical.Unity.LauncherEntry", "Update",
                            GLib.Variant("(sa{sv})", (f"application://{app}.desktop", p)))
        return True
    badges()
    say("READY")
    GLib.timeout_add(1000, badges)   # repeated: the shell under test may still be starting
    GLib.MainLoop().run()


if __name__ == "__main__":
    sys.exit(main())
