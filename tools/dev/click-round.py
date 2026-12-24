#!/usr/bin/env python3
"""Clicks every control of a Shelf app and writes down what each one did. Run by click-round.sh, inside the nested session.

Each control is clicked in a fresh start of the app with the settings put back, so one click can't hide another. What
appears after a click (a menu, a sheet) is clicked too, up to three deep. An effect is anything of: other things on screen, a
file in the throwaway home, a logged tool call, a call on the session bus, a call to a mock, another window."""
import collections
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidrive as ui  # noqa: E402

APP, WANT = sys.argv[1], sys.argv[2:]
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.realpath(f"{HERE}/../..")
CONF, HOME, LOG = os.environ["XDG_CONFIG_HOME"], os.environ["HOME"], os.environ["CLICK_LOG"]
assert "/shelf-clicks." in HOME, "only through click-round.sh"
KEEP = f"{os.path.dirname(HOME)}/keep"
BARE = bool(os.environ.get("CLICK_BARE"))
BIN = {"settings": "shelf-settings", "appstore": "shelf-appstore", "screenshot": "shelf-screenshot"}[APP]
APPID = {"settings": "org.shelf.settings", "appstore": "org.shelf.appstore", "screenshot": ""}[APP]
MENU_LIMIT = 3     # entries tried of a long menu
out = open(f"{ui.OUT}/clicks.jsonl", "a")
rows = []


def panes():
    js = open(f"{SRC}/apps/settings/qml/Panes.js").read()
    ids = re.findall(r'\{ id: "([^"]+)", title', js) + re.findall(r'^    "([a-z-]+/[a-z]+)": \{', js, re.M)
    return ids + ["notifications/app/Firefox", "focus/mode/work"]


PAGES = {"settings": panes, "appstore": lambda: ["discover", "create", "categories", "category:Graphics", "updates", "search:paint", "app:org.example.Paint",
                                               "app:org.gimp.GIMP", "app:org.not.in.Catalog"], "screenshot": lambda: ["toolbar"]}[APP]()


class App:
    def __init__(self, page):
        env = os.environ | {"QT_QPA_GENERIC_PLUGINS": "uitree", "QT_PLUGIN_PATH": f"{ui.BUILD}/uitree/plugins:" + os.environ.get("QT_PLUGIN_PATH", ""),
                            "QT_FORCE_STDERR_LOGGING": "1", "SHELF_FAKE_LOG": LOG}
        args = {"settings": ["--pane", page], "appstore": ["--standalone", "--demo", "--offline", "--page", page], "screenshot": []}[APP]
        if APP == "settings" and not BARE:
            env["SHELF_SETTINGS_INPUT_FIXTURE"] = f"{SRC}/apps/settings/tests/input-fixture.json"
        if APP == "appstore":
            env["SHELF_APPSTORE_APPSTREAM"] = f"{SRC}/apps/appstore/tests/fixtures/appstream.xml"
        self.log = open(f"{ui.OUT}/app.log", "a")
        self.p = subprocess.Popen([BIN, *args], env=env, stderr=self.log, stdout=self.log)
        self.at = None
        end = time.time() + 12
        while time.time() < end:
            if self.dump():
                break
            time.sleep(0.1)
        time.sleep(0.45)
        g = ui.window(APPID, 8) if APPID else [0, 0, 0, 0]
        self.at = (g[0], g[1]) if g else (0, 0)

    def call(self, *args):
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "org.shelf.UiTree." + BIN.replace("-", "_"), "/UiTree", "org.shelf.UiTree", *map(str, args)],
                           capture_output=True, text=True)
        return json.loads(r.stdout)["data"][0] if r.returncode == 0 else None

    def dump(self):
        d = self.call("Dump")
        return json.loads(d) if d else []

    def stop(self):
        self.p.terminate()
        try:
            self.p.wait(3)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()


def controls(d):
    """Keyed so that the same control is found again in the next start."""
    seen, res = collections.Counter(), collections.OrderedDict()
    for w in d:
        for c in w["controls"]:
            if APP == "settings" and c["x"] < 230 and w["width"] > 600:
                c["zone"] = "sidebar"
            k = (c["type"], c["object"], c["name"])
            seen[k] += 1
            c["key"] = json.dumps([*k, seen[k]])
            res[c["key"]] = c
    return res


def texts(d):
    return collections.Counter(t for w in d for t in w["texts"])


def states(d):
    return {k: c["state"] + ("" if c["enabled"] else " off") for k, c in controls(d).items()}


def files():
    res = {}
    for root in (CONF, HOME):
        for d, dirs, names in os.walk(root):
            dirs[:] = [x for x in dirs if x not in ("fonts", "icons", "cache", "qmlcache", "fontconfig")]
            for n in names:
                p = os.path.join(d, n)
                if n.endswith((".lock", ".log")) or "baloo" in p or "ksycoca" in p:
                    continue
                try:
                    res[p] = open(p, "rb").read()
                except OSError:
                    pass
    return res


def changed(a, b):
    res = []
    for p in sorted(set(a) | set(b)):
        if a.get(p) == b.get(p):
            continue
        short = p.replace(CONF, "~conf").replace(HOME, "~")
        if p not in b:
            res.append(f"{short} removed")
            continue
        try:
            old, new = set(a.get(p, b"").decode().splitlines()), b[p].decode().splitlines()
            lines = [x.strip() for x in new if x not in old][:2]
            res.append(f"{short}: " + "; ".join(lines)[:120] if lines else f"{short} changed")
        except UnicodeDecodeError:
            res.append(f"{short} written")
    return res


def lines(p):
    try:
        return open(p).read().splitlines()
    except FileNotFoundError:
        return []


READS = re.compile(r"^(pactl (get|-f|subscribe)|parec|powerprofilesctl (get|list)|systemctl (show|is-|--user is|--user show)|lpstat|lpoptions$|checkupdates|efibootmgr|flatpak remote-ls|flatpak list|"
                   r"timedatectl show|brightnessctl --class=backlight -m|balooctl6 status|secret-tool lookup|claude (--version|auth status)|shelf-app-theme status|bluetoothctl show|rfkill list)")
bus = open(f"{ui.OUT}/bus.log", "w+")
monitor = subprocess.Popen(["dbus-monitor", "--session", "type='method_call'"], stdout=bus, stderr=subprocess.DEVNULL)


def bus_calls(since):
    with open(bus.name, errors="replace") as f:
        f.seek(since)
        s = f.read()
    res = []
    for m in re.finditer(r"^method call .*? destination=(\S+) .*?path=(\S+); interface=(\S+); member=(\S+)\n((?:   .*\n)*)", s, re.M):
        dest, path, iface, member, body = m.groups()
        if "UiTree" in iface or dest == "org.freedesktop.DBus" or member in ("Get", "GetAll", "Introspect", "loadScript", "run", "unloadScript", "RequestName", "AddMatch"):
            continue
        if "Scripting" in path or "a11y" in dest or member in ("Ping", "RegisterClient", "StartServiceByName") or iface.startswith(("com.canonical", "org.kde.KWindow")):
            continue
        args = " ".join(re.findall(r'(?:string "([^"]*)"|(?:double|int32|uint32|boolean) (\S+))', body)[0]) if body and re.search(r"string|double|int32|boolean", body) else ""
        res.append(f"D-Bus {iface.split('.')[-1]}.{member} {args}".strip()[:110])
    return res


def mocks():
    if APP != "settings":
        return []
    res = []
    for service in ("org.freedesktop.NetworkManager", "org.bluez"):
        try:
            for m in ("Set", "ActivateConnection", "AddAndActivateConnection", "AddAndActivateConnection2", "DeactivateConnection", "Disconnect", "Delete", "Connect", "Pair", "RemoveDevice", "StartDiscovery"):
                res += [f"{service.split('.')[-1]} {m} {json.dumps(c.get('args', c.get('body', '')))[:60]}" for c in ui.mock_calls(m, service)]
        except (subprocess.CalledProcessError, AssertionError, KeyError):
            pass
    return res


def windows():
    return collections.Counter(ui.kwin_js('for (const w of workspace.windowList()) if (!w.deleted && w.normalWindow) print("W|" + w.resourceClass + "|" + w.caption + "|" + [w.frameGeometry.width, w.frameGeometry.height, w.minimized, w.fullScreen].join(" "))').splitlines())


def reset():
    for src, dst in ((f"{KEEP}/conf", CONF), (f"{KEEP}/home", HOME)):
        for n in set(os.listdir(dst)) | set(os.listdir(src)):
            a, b = f"{src}/{n}", f"{dst}/{n}"
            if n in ("kwinrc", "fontconfig", ".fonts"):
                if n != "kwinrc":
                    continue
            if os.path.isdir(b) and not os.path.islink(b):
                shutil.rmtree(b, ignore_errors=True)
            elif os.path.lexists(b):
                os.unlink(b)
            if os.path.isdir(a) and not os.path.islink(a):
                shutil.copytree(a, b, symlinks=True)
            elif os.path.lexists(a):
                shutil.copy2(a, b, follow_symlinks=False)


def restore_mocks():
    """The mocks live on between clicks: radios that a click has switched off go on again."""
    addr = os.environ.get("NETMOCK_PRIVATE_SYSTEM_BUS")
    if APP != "settings" or not addr or BARE:
        return
    assert "/run/dbus/" not in addr
    for args in (["org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager", "org.freedesktop.NetworkManager", "WirelessEnabled"],
                 ["org.bluez", "/org/bluez/hci0", "org.bluez.Adapter1", "Powered"]):
        subprocess.run(["busctl", f"--address={addr}", "set-property", *args, "b", "true"], stderr=subprocess.DEVNULL)


def press(app, c):
    x, y = app.at[0] + c["x"], app.at[1] + c["y"]
    kind = c["type"].split("<")[0]
    if "Slider" in c["type"]:
        for f in (0.85, 0.3):
            ui.pointer("move", x + c["width"] * f - 4, y + 8, "wait", 30, "move", x + c["width"] * f, y + 8, "wait", 40, "click")
            time.sleep(0.2)
        return
    if "field" in c["kinds"]:
        ui.pointer("move", x + 8, y + c["height"] / 2, "wait", 40, "click")
        time.sleep(0.15)
        ui.type_text("77" if re.search("cap", c["object"], re.I) else "abc")
        ui.key(ui.TAB, 0.2)
        return
    dx = c["width"] / 2
    # a wide row with its own control at the right end: hit the row's label, not the control
    if c["width"] > 380 and kind.startswith(("SettingRow", "LinkRow", "ValueLinkRow", "AppRow")):
        dx = 60
    ui.pointer("move", x + dx - 3, y + c["height"] / 2 - 1, "wait", 30, "move", x + dx, y + c["height"] / 2, "wait", 60, "click")


def follow(page, path):
    """Starts the app and clicks down the path. -> (app, state before the last click) or (app, None) if the way is gone."""
    app = App(page)
    for i, key in enumerate(path):
        c = controls(app.dump()).get(key)
        if not c:
            return app, None
        app.call("Reveal", "i", c["id"])
        time.sleep(0.25)
        c = controls(app.dump()).get(key)
        if not c:
            return app, None
        if i == len(path) - 1:
            return app, c
        press(app, c)
        time.sleep(0.6)
    return app, None


def explore(page, path, known, depth):
    app, c = follow(page, path)
    row = {"app": APP, "page": page, "path": [json.loads(k) for k in path], "enabled": True, "effects": []}
    fresh = {}
    if c is None:
        row["effects"] = ["(not reachable again)"]
        row["lost"] = True
    else:
        row |= {"name": c["name"], "type": c["type"].split("<")[0], "object": c["object"], "state": c["state"]}
        first = texts(app.dump())
        time.sleep(0.25)
        before, f0, l0, w0, m0 = app.dump(), files(), len(lines(LOG)), windows(), mocks()
        c = controls(before).get(path[-1], c)   # a list may have settled elsewhere since
        moving = set((first - texts(before)) + (texts(before) - first))
        since = os.path.getsize(bus.name)
        press(app, c)
        time.sleep(0.75)
        after = app.dump()
        fx = []
        if app.p.poll() is not None:
            fx.append("closes the app")
        else:
            sa, sb = states(before), states(after)
            t0, t1 = texts(before), texts(after)
            plus = [t for t in (t1 - t0) if t not in moving and not re.fullmatch(r"\d?\d[:.]\d\d.*", t)]
            minus = [t for t in (t0 - t1) if t not in moving and not re.fullmatch(r"\d?\d[:.]\d\d.*", t)]
            if plus:
                fx.append("shows " + ", ".join(repr(t[:40]) for t in plus[:3]))
            elif minus:
                fx.append("hides " + ", ".join(repr(t[:40]) for t in minus[:3]))
            diff = [f"{json.loads(k)[2][-40:]}: {sa[k]} -> {sb[k]}" for k in sa if k in sb and sa[k] != sb[k]]
            fx += [d[:150] for d in diff[:2]]
            was = controls(before)
            fresh = {k: v for k, v in controls(after).items() if k not in known and k not in was}
            if not fx:
                fx += ["now there: " + (v["name"] or v["object"] or v["type"])[-40:] for k, v in controls(after).items() if k not in was][:2]
        fx += changed(f0, files())[:3]
        fx += [x[:140] for x in lines(LOG)[l0:] if not READS.match(x)][:3]
        fx += list(dict.fromkeys(bus_calls(since)))[:3]
        fx += mocks()[len(m0):][:2]
        w1 = windows()
        if app.p.poll() is None and w1 != w0:
            fx += ["window " + w[2:] for w in (w1 - w0)][:2]
        if app.p.poll() is None and "field" not in c["kinds"]:
            row["shot"] = None
        row["effects"] = fx
    app.stop()
    ui.quit_apps(*["shelf-finder", "shelf-preview", "shelf-jarvis", "shelf-calculator"])
    ui.shell("CloseAll")
    reset()
    restore_mocks()
    rows.append(row)
    out.write(json.dumps(row) + "\n")
    out.flush()
    print(("     " if row["effects"] else "DEAD ") + page + " / " + " / ".join(p[2] or p[1] or p[0] for p in row["path"]) + "  ->  " + " | ".join(row["effects"])[:300], flush=True)
    # an entry of a menu leads nowhere further, and the panes behind the rows are pages of their own
    entry = c is not None and "PopupItem" in c["type"]
    paged = APP == "settings" and any(e.startswith("window org.shelf.settings") for e in row["effects"])
    if depth < 3 and fresh and not entry and not paged:
        items = [k for k, v in fresh.items() if v["enabled"]]
        menu = [k for k in items if "Popup" in fresh[k]["type"] or "Menu" in fresh[k]["type"] or fresh[k]["type"] == "" or re.match(r"(Popup|Overlay)", fresh[k]["type"])]
        if len(menu) > MENU_LIMIT + 1:
            keep = set(menu[:2] + menu[-(MENU_LIMIT - 2):])
            items = [k for k in items if k not in menu or k in keep]
        if len(items) <= 60:
            for k in items:
                explore(page, path + [k], known | set(fresh), depth + 1)


time.sleep(4)
ui.hold_pointer()
if APP == "settings" and not BARE:
    os.makedirs(f"{CONF}/autostart", exist_ok=True)
    open(f"{CONF}/autostart/org.kde.kate.desktop", "w").write("[Desktop Entry]\nType=Application\nName=Kate\nExec=kate\n")
os.makedirs(KEEP)
shutil.copytree(CONF, f"{KEEP}/conf", symlinks=True)
shutil.copytree(HOME, f"{KEEP}/home", symlinks=True)
sidebar_done = False
tried = set()
for page in PAGES:
    if WANT and page not in WANT and not (page == "wifi" and "sidebar" in WANT):
        continue
    app = App(page)
    d = app.dump()
    found = controls(d)
    ui.capture(f"{APP}-{page.replace('/', '-').replace(':', '-')}")
    app.stop()
    for k, c in found.items():
        if c.get("zone") == "sidebar" and (sidebar_done or (WANT and "sidebar" not in WANT)):
            continue
        if APP == "appstore" and c["type"].startswith(("Sidebar", "TextInput<Sidebar", "TrafficLights")):   # the same on every page
            if k in tried:
                continue
            tried.add(k)
        if not c["enabled"]:
            row = {"app": APP, "page": page, "path": [json.loads(k)], "enabled": False, "name": c["name"], "type": c["type"].split("<")[0], "effects": ["dimmed"]}
            rows.append(row)
            out.write(json.dumps(row) + "\n")
            continue
        if page == "wifi" and "sidebar" in WANT and "wifi" not in WANT and c.get("zone") != "sidebar":
            continue
        try:
            explore(page, [k], set(found), 1)
        except Exception as e:  # noqa: BLE001: the next control still tells something
            print("ERROR", page, k, repr(e), flush=True)
            reset()
    sidebar_done = True
monitor.kill()
dead = [r for r in rows if r["enabled"] and not r["effects"]]
print(f"clicked {sum(r['enabled'] for r in rows)}, dimmed {sum(not r['enabled'] for r in rows)}, no effect {len(dead)}")
ui.finish()
