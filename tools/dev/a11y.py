"""What a screen reader sees of the apps in the nested session (AT-SPI), for scripts that run on uidrive.py. Import it before any
app is started: it turns accessibility on for this session's private bus only."""
import os
import subprocess
import time

os.environ["ATSPI_DBUS_IMPLEMENTATION"] = "dbus-daemon"      # dbus-broker needs systemd activation, a private bus has none
os.environ["QT_LINUX_ACCESSIBILITY_ALWAYS_ON"] = "1"
assert os.environ.get("XDG_RUNTIME_DIR", "").startswith(os.path.dirname(os.environ["HOME"].rstrip("/"))) or "/tmp" in os.environ["HOME"], "nested session only"
_launcher = subprocess.Popen(["/usr/lib/at-spi-bus-launcher", "--launch-immediately"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
subprocess.run(["gdbus", "call", "--session", "--dest", "org.a11y.Bus", "--object-path", "/org/a11y/bus", "--method", "org.freedesktop.DBus.Properties.Set",
                "org.a11y.Status", "IsEnabled", "<true>"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

import gi  # noqa: E402

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib  # noqa: E402

Atspi.init()
ACT = {"push button", "button", "check box", "radio button", "toggle button", "menu item", "check menu item", "radio menu item", "page tab", "combo box", "slider", "entry", "text", "link",
       "spin button", "push button menu", "list item", "table cell", "tree item", "password text", "editable text"}


def _pump():
    c = GLib.MainContext.default()
    while c.pending():
        c.iteration(False)


def app(name, wait=8):
    """The application whose AT-SPI name contains `name`."""
    end = time.time() + wait
    while True:
        _pump()
        d = Atspi.get_desktop(0)
        for i in range(d.get_child_count()):
            a = d.get_child_at_index(i)
            try:
                if a and name in (a.get_name() or ""):
                    return a
            except GLib.Error:
                pass
        if time.time() > end:
            return None
        time.sleep(0.3)


def walk(node, depth=0, limit=40):
    """(node, role, name, states, [x, y, w, h] in its window) of everything on screen below it."""
    if node is None or depth > limit:
        return
    try:
        node.clear_cache_single()
        states = node.get_state_set()
        role, name = node.get_role_name(), node.get_name() or ""
        r = node.get_component_iface().get_extents(Atspi.CoordType.WINDOW) if node.get_component_iface() else None
        box = [r.x, r.y, r.width, r.height] if r else [0, 0, 0, 0]
        count = node.get_child_count()
    except GLib.Error:
        return
    shown = states.contains(Atspi.StateType.SHOWING) or depth < 2
    if shown:
        yield node, role, name, states, box
        for i in range(min(count, 600)):
            try:
                child = node.get_child_at_index(i)
            except GLib.Error:
                continue
            yield from walk(child, depth + 1, limit)


def controls(name):
    a = app(name)
    return [t for t in walk(a) if t[1] in ACT or t[3].contains(Atspi.StateType.FOCUSABLE)] if a else []


def find(name, text, role=None, wait=5):
    """[x, y, w, h] in the window of the control called `text`; None if there is none."""
    end = time.time() + wait
    while True:
        a = app(name)
        label = None   # a row's label has the name of the control beside it: the control is meant
        for _, r, n, _, box in walk(a) if a else []:
            if (n == text or (text.endswith("*") and n.startswith(text[:-1]))) and (role is None or r == role) and box[2] > 0:
                if role is not None or r != "label":
                    return box
                label = label or box
        if label:
            return label
        if time.time() > end:
            return None
        time.sleep(0.3)


def focused(name):
    a = app(name)
    on = [t for t in walk(a) if t[3].contains(Atspi.StateType.FOCUSED)] if a else []
    # a list calls its current row focused all the time, and a scroll area's viewport repeats the area without its name
    real = [t for t in on if t[1] not in ("list item", "table cell", "tree item") and t[2]]
    return (real or on or [None])[-1]
