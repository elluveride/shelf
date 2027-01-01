#!/usr/bin/env python3
"""shelf-phone-link for real, on loopback and a private bus (dbus-run-session), against the made-up phone of tools/dev/fakephone.py and against
strangers and phones that lie. Everything it may touch lies in a temporary folder. test_link.py <shelf-phone-link> [test...]"""
import hashlib
import json
import os
import re
import resource
import shutil
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/dev"))
import fakephone as f  # noqa: E402

import warnings  # noqa: E402
from gi.repository import Gio, GLib  # noqa: E402

warnings.simplefilter("ignore", ResourceWarning)
# The service answers only the programs installed next to it: here this Python stands in for them
PLACE = tempfile.TemporaryDirectory(prefix="shelf-phone-place-")
BIN = Path(PLACE.name, "bin")
BIN.mkdir()
Path(PLACE.name, "lib").mkdir()
LINK = sys.argv.pop(1)
if inside := os.environ.get("SHELF_PHONE_LINK"):   # tools/dev/phone-sandbox.sh starts this one
    os.environ["SHELF_PHONE_LINK"] = str(shutil.copy2(inside, Path(PLACE.name, "lib/inside")))
else:
    LINK = shutil.copy2(LINK, Path(PLACE.name, "lib/shelf-phone-link"))
for program in ("shelf-phone", "shelf-shell", "shelf-finder"):
    (BIN / program).symlink_to(os.path.realpath("/proc/self/exe"))
if "/run/user/" in os.environ["DBUS_SESSION_BUS_ADDRESS"]:
    sys.exit("only on a private bus: dbus-run-session --config-file=tools/dev/bare-bus.conf -- test_link.py ...")
threading.Thread(target=GLib.MainLoop().run, daemon=True).start()


def bus(name=None):
    c = Gio.DBusConnection.new_for_address_sync(os.environ["DBUS_SESSION_BUS_ADDRESS"], Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
    c.set_exit_on_close(False)
    if name:
        c.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName", GLib.Variant("(su)", (name, 4)), None, 0, 5000, None)
    return c


class Refused(Exception):
    def __init__(self, e):
        self.name = Gio.DBusError.get_remote_error(e) or ""
        super().__init__(e.message.removeprefix(f"GDBus.Error:{self.name}: "))


def call(con, name, path, interface, method, signature="()", args=(), timeout=25):
    try:
        out = con.call_sync(name, path, interface, method, GLib.Variant(signature, args), None, Gio.DBusCallFlags.NO_AUTO_START, int(timeout * 1000), None).unpack()
    except GLib.Error as e:
        raise Refused(e) from None
    return out[0] if out else None


class Center:
    """A notification server that keeps what it is told"""
    I = "org.freedesktop.Notifications"
    XML = """<node><interface name="org.freedesktop.Notifications">
      <method name="Notify"><arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/>
        <arg type="as" direction="in"/><arg type="a{sv}" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="out"/></method>
      <method name="CloseNotification"><arg type="u" direction="in"/></method></interface></node>"""

    def __init__(self):
        self.now, self.next, self.all = {}, 1, []
        self.b = bus(self.I)
        self.b.register_object("/org/freedesktop/Notifications", Gio.DBusNodeInfo.new_for_xml(self.XML).interfaces[0], self._called, None, None)

    def _called(self, con, sender, path, interface, method, args, invocation):
        a = args.unpack()
        if method == "CloseNotification":
            if self.now.pop(a[0], None):
                self.signal("NotificationClosed", "(uu)", (a[0], 3))
            return invocation.return_value(None)
        app, old, icon, title, body, actions, hints, timeout = a
        i = old if old in self.now else self.next
        self.next = max(self.next, i) + 1
        self.now[i] = {"id": i, "app": app, "icon": icon, "title": title, "body": body, "actions": actions, "timeout": timeout, "hints": hints}
        self.all.append(self.now[i])
        invocation.return_value(GLib.Variant("(u)", (i,)))

    def signal(self, name, signature, args):
        self.b.emit_signal(None, "/org/freedesktop/Notifications", self.I, name, GLib.Variant(signature, args))

    def dismiss(self, i, why=2):
        self.now.pop(i, None)
        self.signal("NotificationClosed", "(uu)", (i, why))

    def press(self, i, action):
        self.signal("ActionInvoked", "(us)", (i, action))
        self.dismiss(i)

    def reply(self, i, text):
        self.signal("NotificationReplied", "(us)", (i, text))
        self.dismiss(i)

    def find(self, **want):
        return next((n for n in list(self.now.values()) if all(n[k] == v for k, v in want.items())), None)


CENTER = Center()
WINDOWS = {}      # the connections that hold the names of Phone Mirroring and Phone Camera
SIGNALS = []
LISTEN = bus()
LISTEN.signal_subscribe(None, "org.shelf.Phone1", None, "/Phone", None, 0, lambda c, sender, path, i, member, args: SIGNALS.append((member, [str(x) for x in args.unpack()])))


def has(name):
    return call(LISTEN, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "(s)", (name,))


class App:
    """One of Shelf's programs: owns its name while it calls"""
    SIGNATURES = {"AnswerCode": "(sb)", "SetFeature": "(sb)", "Threads": "(i)", "Messages": "(sxi)", "SendText": "(sss)", "SendFiles": "(as)", "AnswerFiles": "(ub)", "StopFiles": "(u)",
                  "Copied": "(s)", "SendPage": "(ss)", "Ring": "(b)"}

    def __init__(self, name):
        self.b = bus(name)

    def __getattr__(self, method):
        def go(*args, timeout=25):
            out = call(self.b, "org.shelf.Phone1", "/Phone", "org.shelf.Phone1", method, self.SIGNATURES.get(method, "()"), args, timeout)
            return json.loads(out) if isinstance(out, str) and out[:1] == "{" else out
        return go


PHONE, TEXTS, SHELL, FINDER, NOBODY = (App(n) for n in ("org.shelf.PhoneApp", "org.shelf.Messages", "org.shelf.Shell", "org.shelf.Finder", None))


def cut(p):
    """The phone is out of reach, all at once"""
    try:
        p.wire.sock.shutdown(socket.SHUT_RDWR)
    except OSError:
        pass
    p.wire.close()


def until(test, secs=8):
    end = time.monotonic() + secs
    while time.monotonic() < end:
        if got := test():
            return got
        time.sleep(0.02)
    return None


class Service(unittest.TestCase):
    SECRETS = []

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="shelf-phone-")
        self.home = Path(self.tmp.name)
        for d in ("run", "config/shelf", "data", "Downloads"):
            (self.home / d).mkdir(parents=True)
        (self.home / "run").chmod(0o700)
        (self.home / "config/user-dirs.dirs").write_text(f'XDG_DOWNLOAD_DIR="{self.home}/Downloads"\n')
        (self.home / "config/shelf/phone-on").touch()
        self.env = {**os.environ, "HOME": str(self.home), "XDG_CONFIG_HOME": str(self.home / "config"), "XDG_DATA_HOME": str(self.home / "data"), "XDG_CACHE_HOME": str(self.home / "cache"),
                    "XDG_RUNTIME_DIR": str(self.home / "run"), "SHELF_PHONE_LISTEN": "127.0.0.1", "SHELF_CRASH_TAG": os.environ.get("SHELF_CRASH_TAG", "test"), "QT_FORCE_STDERR_LOGGING": "1", "LANG": "C.UTF-8"}
        self.env.pop("SHELF_PHONE_PORT", None)
        CENTER.now.clear()
        CENTER.all.clear()
        SIGNALS.clear()
        self.log = self.home / "log"
        self.phones = []
        self.run_link()

    def run_link(self):
        with open(self.log, "ab") as log:
            self.p = subprocess.Popen([LINK], env=self.env, stdout=log, stderr=log)
        self.assertTrue(until(lambda: has("org.shelf.Phone1")), self.log.read_text())

    def end_link(self):
        if self.p.poll() is None:
            self.p.terminate()
        code = self.p.wait(10)
        self.assertEqual(code, 0, self.log.read_text())
        until(lambda: not has("org.shelf.Phone1"))

    def tearDown(self):
        for p in self.phones:
            if p.wire:
                cut(p)
        self.end_link()
        log = self.log.read_text()
        for word in ("Mara", "Lindholm", "555", "Galaxy", "boat", "bread"):   # who and what never gets into the log
            self.assertNotIn(word, log)
        self.assertNotIn("SHELF-PHONE:", log)
        self.tmp.cleanup()

    # -- helpers
    @property
    def pid(self):
        """The service itself, not the sandbox's script around it"""
        return call(LISTEN, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetConnectionUnixProcessID", "(s)", ("org.shelf.Phone1",))

    def link(self):
        PHONE.StartPairing()
        link = PHONE.Pairing()["link"]
        self._port = f.read_link(link, loopback=True)[0]
        return link

    def phone(self, name="phone", **kw):
        p = f.Phone(self.home / "phones" / name, **kw)
        self.phones.append(p)
        return p

    def paired(self, **kw):
        p = self.phone(**kw)
        p.pair(self.link())
        p.start()
        self.assertTrue(until(lambda: "battery" in PHONE.State()))
        return p

    def raw(self, p=None, pin=None):
        """A connection without the made-up phone's manners"""
        p = p or self.phone("raw")
        return f.Wire(self.port, p.key, p.cert, pin)

    @property
    def port(self):
        if not hasattr(self, "_port"):
            PHONE.StartPairing()
            self.link()
            PHONE.StopPairing()
        return self._port

    def closed(self, wire, why=None, secs=6, wait=True):
        """The PC hangs up, and says why if it can; wait=False believes its goodbye"""
        said = None
        try:
            while True:
                m = wire.hear(secs)
                if m["t"] == "bye":
                    said = m["why"]
                    if not wait:
                        wire.close()
                        return said
        except EOFError:
            pass
        except TimeoutError:
            self.fail("still open")
        if why:
            self.assertEqual(said, why)
        return said

    def refused(self, call, *args, name="org.shelf.Phone1.Error", why=None):
        with self.assertRaises(Refused) as e:
            call(*args)
        self.assertEqual(e.exception.name, name)
        if why:
            self.assertEqual(str(e.exception), why)


class Switch(unittest.TestCase):
    def test_off_means_no_process(self):
        with tempfile.TemporaryDirectory() as d:
            r = subprocess.run([LINK], env={**os.environ, "HOME": d, "XDG_CONFIG_HOME": d, "XDG_DATA_HOME": d + "/data", "XDG_RUNTIME_DIR": d}, capture_output=True, timeout=10)
            self.assertEqual(r.returncode, 0)
            self.assertFalse(has("org.shelf.Phone1"))
            self.assertFalse(Path(d + "/data").exists())


class Pairing(Service):
    def test_qr(self):
        p = self.paired()
        s = NOBODY.State()
        self.assertTrue(s["paired"] and s["connected"])
        self.assertEqual((s["name"], s["battery"], s["system"]), ("Galaxy S23", 82, "Android 16"))
        self.assertEqual(s["networks"], ["127.0.0.0/24"])
        self.assertEqual(PHONE.Pairing(), {})
        self.assertTrue(until(lambda: p.pc_can), "the PC says what it can")
        self.assertNotIn("clipboard", p.pc_can)      # off until somebody wants it
        self.assertIn("files", p.pc_can)
        # again after a restart, and the key stays
        pc = json.loads(p.known.read_text())["pc"]
        self.end_link()
        self.assertTrue(until(lambda: p.ended))
        self.env["SHELF_PHONE_PORT"] = str(json.loads(p.known.read_text())["port"])
        self.run_link()
        p.again(json.loads(p.known.read_text())["port"])
        p.start()
        self.assertTrue(until(lambda: NOBODY.State()["connected"]))
        self.assertEqual(json.loads(p.known.read_text())["pc"], pc)
        for file, mode in (("data/shelf/phone", 0o700), ("data/shelf/phone/pc.pem", 0o600), ("data/shelf/phone/phone.json", 0o600)):
            self.assertEqual((self.home / file).stat().st_mode & 0o777, mode, file)

    def test_secret_works_once_and_only_while_open(self):
        link = self.link()
        port, pc, secret, _ = f.read_link(link, loopback=True)
        PHONE.StopPairing()
        a = self.phone("a")
        with self.assertRaises(f.Bad) as e:
            a.pair(link)
        self.assertEqual(str(e.exception), "not-paired")
        b = self.phone("b")
        b.pair(self.link())
        with self.assertRaises(f.Bad):               # the old code, now that somebody is paired
            a.pair(link)
        self.assertEqual(NOBODY.State()["name"], "Galaxy S23")

    def test_wrong_proofs_end_it(self):
        port, pc, secret, _ = f.read_link(self.link(), loopback=True)
        for i in range(5):
            self.assertTrue(PHONE.Pairing())
            w = self.raw(self.phone(f"x{i}"))
            w.say("hello", v=2, name="x", app="0")
            self.assertFalse(w.want("hello")["paired"])
            w.say("pair.qr", proof=f.b64(bytes(32)))
            self.closed(w, "not-paired")
        self.assertEqual(PHONE.Pairing(), {})

    def test_proof_of_another_key(self):
        """Somebody in the middle can't hand on a proof: it holds both hashes"""
        port, pc, secret, _ = f.read_link(self.link(), loopback=True)
        honest, thief = self.phone("honest"), self.phone("thief")
        w = self.raw(thief)
        w.say("hello", v=2, name="x", app="0")
        w.want("hello")
        w.say("pair.qr", proof=f.b64(f.proof(secret, "phone", pc, honest.hash)))
        self.closed(w, "not-paired")
        self.assertFalse(NOBODY.State()["paired"])

    def test_code(self):
        PHONE.StartPairing()
        port = f.read_link(PHONE.Pairing()["link"], loopback=True)[0]
        p, seen = self.phone(), []

        def confirm(code):
            seen.append(code)
            return True
        t = threading.Thread(target=lambda: p.pair_by_code(port, confirm), daemon=True)
        t.start()
        self.assertTrue(until(lambda: PHONE.Pairing().get("code") and seen))
        here = PHONE.Pairing()
        self.assertEqual(here["code"], seen[0])
        self.assertEqual(here["candidate"], "Galaxy S23")
        self.assertFalse(NOBODY.State()["paired"])
        PHONE.AnswerCode("000000" if here["code"] != "000000" else "1", True)      # not the code on the screen
        self.assertFalse(PHONE.Pairing()["accepted"])
        PHONE.AnswerCode(here["code"], True)
        t.join(5)
        self.assertTrue(until(lambda: NOBODY.State()["paired"]))

    def test_code_refused_here(self):
        PHONE.StartPairing()
        port = f.read_link(PHONE.Pairing()["link"], loopback=True)[0]
        p, out = self.phone(), []

        def go():
            try:
                p.pair_by_code(port, lambda c: True)
            except (f.Bad, EOFError) as e:
                out.append(str(e))
        t = threading.Thread(target=go, daemon=True)
        t.start()
        self.assertTrue(until(lambda: PHONE.Pairing().get("code")))
        PHONE.AnswerCode(PHONE.Pairing()["code"], False)
        t.join(5)
        self.assertTrue(out)
        self.assertFalse(NOBODY.State()["paired"])
        self.assertEqual(PHONE.Pairing(), {})

    def test_code_by_two(self):
        PHONE.StartPairing()
        port = f.read_link(PHONE.Pairing()["link"], loopback=True)[0]
        a, b = (f.Wire(port, p.key, p.cert) for p in (self.phone("a"), self.phone("b")))
        for w in (a, b):
            w.say("hello", v=2, name="x", app="0")
            w.want("hello")
        a.say("pair.start")
        a.want("pair.commit")
        b.say("pair.start")
        self.closed(b, "busy")
        a.say("pair.ok")                              # before there is a code
        self.closed(a, "not-paired")
        self.assertFalse(NOBODY.State()["paired"])

    def test_unpair(self):
        p = self.paired()
        p.note("k", "com.whatsapp", "Mara Lindholm", "hi")
        self.assertTrue(until(lambda: CENTER.find(title="Mara Lindholm")))
        PHONE.Unpair()
        self.assertTrue(until(lambda: p.ended))
        self.assertFalse(p.known.exists())
        self.assertTrue(until(lambda: not CENTER.find(title="Mara Lindholm")))
        self.assertFalse((self.home / "data/shelf/phone/phone.json").exists())
        self.assertFalse((self.home / "run/shelf-phone").exists())
        w = self.raw(p)
        w.say("hello", v=2, name="x", app="0")
        self.closed(w, "not-paired")

    def test_unpaired_by_the_phone(self):
        p = self.paired()
        p.wire.say("unpair")
        self.assertTrue(until(lambda: not NOBODY.State()["paired"]))


class UnpairMidway(Service):
    """Unpaired, here or on the phone, while a question is open: it goes, and a late yes does nothing"""
    def both(self, begin, after):
        for here in (True, False):
            with self.subTest(unpaired="here" if here else "on the phone"):
                p = self.phone(f"p{here}")
                p.pair(self.link())
                p.wire.say("state", battery=50, charging=False, system="android", release="16", can=["files", "scan", "screen", "screen.control", "camera"])
                self.assertTrue(until(lambda: "camera" in PHONE.State()["can"]))
                got = begin(p)
                PHONE.Unpair() if here else p.wire.say("unpair")
                self.assertTrue(until(lambda: not NOBODY.State()["paired"]))
                after(p, got)
                self.assertEqual(PHONE.Transfers()["list"], [])
                self.assertEqual(list((self.home / "Downloads").iterdir()), [])
                self.assertTrue(until(lambda: not CENTER.now), CENTER.now)
                cut(p)

    def test_file_from_the_phone(self):
        def begin(p):
            p.wire.say("file.offer", id=2, files=[{"name": "a.txt", "size": 1}], **{"for": "files"})
            return until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))["id"]

        def after(p, note):
            self.assertTrue(until(lambda: note not in CENTER.now))
            CENTER.press(note, "accept")                     # the press was on its way already
            PHONE.AnswerFiles(2, True)
        self.both(begin, after)

    def test_file_to_the_phone(self):
        src = self.home / "a.txt"
        src.write_text("x")

        def begin(p):
            FINDER.SendFiles([str(src)])
            return p.wire.want("file.offer")["id"]

        def after(p, i):
            try:
                p.wire.say("file.answer", id=i, file=0, at=0)
                self.assertNotIn("file.end", [m["t"] for m in iter(lambda: p.wire.hear(3), None)])
            except (OSError, EOFError):
                pass
        self.both(begin, after)

    def film(self, what, side, name):
        con = WINDOWS.get(name) or WINDOWS.setdefault(name, bus(name))

        def begin(p):
            out, fds = con.call_with_unix_fd_list_sync("org.shelf.Phone1", "/Phone", "org.shelf.Phone1", "StartVideo", GLib.Variant("(ssi)", (what, side, 800)), None, 0, 5000, None, None)
            p.wire.want("video.start")
            s = socket.socket(fileno=fds.steal_fds()[out.unpack()[0]])
            s.settimeout(5)
            return s

        def after(p, s):
            data = b""
            while got := s.recv(4096):
                data += got
            self.assertEqual(json.loads(data[5:]), {"t": "end", "why": "gone"})
        self.both(begin, after)

    def test_screen(self):
        self.film("screen", "", "org.shelf.PhoneScreen")

    def test_camera(self):
        self.film("camera", "back", "org.shelf.PhoneCamera")

    def test_scan(self):
        """A scan that was asked of the old phone: what the next one calls a scan is asked about like any file"""
        p = self.phone("old")
        p.pair(self.link())
        p.wire.say("state", battery=50, charging=False, system="android", release="16", can=["files", "scan"])
        self.assertTrue(until(lambda: "scan" in PHONE.State()["can"]))
        t = threading.Thread(target=PHONE.Scan)
        t.start()
        p.wire.say("done", re=p.wire.want("scan.start")["re"], ok=True)
        t.join(5)
        PHONE.Unpair()
        cut(p)
        p = self.phone("new")
        p.pair(self.link())
        p.wire.say("file.offer", id=2, files=[{"name": "a.pdf", "size": 1}], **{"for": "scan"})
        self.assertTrue(until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file")))
        self.assertEqual(list((self.home / "Downloads").iterdir()), [])


class Bus(unittest.TestCase):
    def test_ends_with_the_bus(self):
        """Its bus dies: so does it, and the port is free"""
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "shelf").mkdir()
            (Path(d) / "shelf/phone-on").touch()
            s = socket.socket()
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
            s.close()
            b = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
            p = subprocess.Popen([LINK], env={**os.environ, "HOME": d, "XDG_CONFIG_HOME": d, "XDG_DATA_HOME": d, "XDG_RUNTIME_DIR": d, "SHELF_PHONE_LISTEN": "127.0.0.1", "SHELF_PHONE_PORT": str(port),
                                              "DBUS_SESSION_BUS_ADDRESS": b.stdout.readline().strip()})

            def there():
                with socket.socket() as c:
                    return c.connect_ex(("127.0.0.1", port)) == 0
            self.assertTrue(until(there))
            b.terminate()
            self.assertEqual(p.wait(10), 0)
            self.assertFalse(there())
            b.wait(5)
            b.stdout.close()


class Port(Service):
    def test_taken(self):
        """Another program has the port: no code and no digits here, whatever a phone hears there; and it goes on as soon as the port is free"""
        self.end_link()
        with socket.create_server(("127.0.0.1", 0)) as other:
            self.env["SHELF_PHONE_PORT"] = str(other.getsockname()[1])
            self.run_link()
            PHONE.StartPairing()
            s = PHONE.State()
            self.assertEqual((s["trouble"], s["listening"], PHONE.Pairing().get("code", "")), ("port", False, ""))
        self.assertTrue(until(lambda: not PHONE.State().get("trouble"), 6))
        self.phone().pair(self.link())
        self.assertTrue(until(lambda: NOBODY.State()["paired"]))

    def test_again_at_once(self):
        """Killed with the phone on the line, and started again on the same port"""
        p = self.paired()
        self.env["SHELF_PHONE_PORT"] = str(self.port)
        for _ in range(3):
            os.kill(self.pid, 9)
            self.p.wait()
            self.assertTrue(until(lambda: not has("org.shelf.Phone1")))
            self.run_link()
            self.assertFalse(PHONE.State().get("trouble"))
            p.again(self.port)
            p.start()
            self.assertTrue(until(lambda: NOBODY.State()["connected"]))


class Strangers(Service):
    def hello(self, w):
        w.say("hello", v=2, name="x", app="0")

    def test_nobody_gets_in_when_nothing_is_open(self):
        w = self.raw()
        self.hello(w)
        self.closed(w, "not-paired")

    def test_every_message_before_pairing(self):
        """Whatever a stranger says that isn't for strangers ends it, and nothing of it is used"""
        PHONE.StartPairing()
        port = f.read_link(PHONE.Pairing()["link"], loopback=True)[0]
        for name, fields in f.SPEC["phone"].items():
            if name in f.SPEC["stranger"]:
                continue
            w = f.Wire(port, *f.make_identity(self.home / "phones/s")[:2])
            self.hello(w)
            w.want("hello")
            w.say(name, **sample(fields))
            self.assertIn(self.closed(w), ("not-paired",), name)
        self.assertFalse(NOBODY.State()["connected"])
        self.assertEqual(CENTER.all, [])

    def test_without_certificate(self):
        port = self.port
        PHONE.StartPairing()
        w = f.Wire(port)
        self.hello(w)
        self.closed(w, "bad-message")

    def test_old_tls(self):
        with self.assertRaises((ssl.SSLError, ConnectionError, OSError)):
            p = self.phone()
            w = f.Wire(self.port, p.key, p.cert, version=ssl.TLSVersion.TLSv1_2)
            self.hello(w)
            w.hear(3)

    def test_plain_noise(self):
        for data in (b"GET / HTTP/1.1\r\n\r\n", os.urandom(4000), b""):
            s = socket.create_connection(("127.0.0.1", self.port), 5)
            s.settimeout(15)
            s.sendall(data)
            try:
                while s.recv(4096):
                    pass
            except ConnectionError:
                pass
            s.close()
        self.assertIsNone(self.p.poll())

    def test_big_frame(self):
        w = self.raw()
        w.raw(struct.pack(">IB", f.LIMITS["frameNew"] + 1, 1) + b"x" * 100)
        self.closed(w, "bad-message")

    def test_files_and_pictures_from_strangers(self):
        for data in (f.file_frame(2, 0, 0, b"x"), f.video_frame(1, 1, 0, 0, b"x")):
            w = self.raw()
            w.raw(data)
            self.closed(w, "bad-message")

    def test_flood(self):
        PHONE.StartPairing()
        w = self.raw()
        self.hello(w)
        try:
            for _ in range(2000):
                w.say("later-version-says-this")
        except (OSError, ssl.SSLError):
            pass
        self.closed(w)

    def test_places(self):
        """One device holds two places at the most; another still gets in"""
        held = [socket.create_connection(("127.0.0.1", self.port), 5) for _ in range(6)]
        time.sleep(0.3)
        gone = 0
        for s in held:
            s.settimeout(0.3)
            try:
                gone += s.recv(1) == b""
            except TimeoutError:
                pass
            except ConnectionError:
                gone += 1
        self.assertEqual(gone, 4)
        s = socket.socket()
        s.bind(("127.0.0.2", 0))
        s.connect(("127.0.0.1", self.port))
        s.settimeout(0.5)
        with self.assertRaises(TimeoutError):
            s.recv(1)
        far = socket.socket()                         # not from the card's own network
        far.bind(("127.0.9.9", 0))
        far.connect(("127.0.0.1", self.port))
        far.settimeout(3)
        try:
            self.assertEqual(far.recv(1), b"")
        except ConnectionError:
            pass
        for x in (*held, s, far):
            x.close()

    def test_patience(self):
        s = socket.create_connection(("127.0.0.1", self.port), 5)
        s.settimeout(f.LIMITS["seconds"] + 4)
        began = time.monotonic()
        try:
            self.assertEqual(s.recv(1), b"")
        except ConnectionError:
            pass
        self.assertGreater(time.monotonic() - began, f.LIMITS["seconds"] - 2)

    def test_version(self):
        w = self.raw()
        w.say("hello", v=1, name="x", app="0")
        self.closed(w, "version")

    def test_a_second_phone(self):
        self.paired()
        w = self.raw(self.phone("other"))
        self.hello(w)
        self.closed(w, "not-paired")
        self.assertTrue(NOBODY.State()["connected"])

    def test_resumption(self):
        """A session ticket opens nothing: there is none, or the certificate still counts"""
        p = self.paired()
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname, ctx.verify_mode = False, ssl.CERT_NONE
        ctx.minimum_version = ssl.TLSVersion.TLSv1_3
        port = json.loads(p.known.read_text())["port"]
        s = ctx.wrap_socket(socket.create_connection(("127.0.0.1", port), 5))
        self.assertFalse(s.session_reused)
        s.settimeout(0.5)
        try:
            s.recv(1)
        except (TimeoutError, OSError):
            pass
        session = s.session
        s.close()
        if session and session.has_ticket:
            s = ctx.wrap_socket(socket.create_connection(("127.0.0.1", port), 5), session=session)
            self.assertFalse(s.session_reused)
            s.close()


def sample(fields, long=False):
    """Made-up values for every field of a message, as long as they may be if `long`"""
    def one(kind):
        kind = kind.removesuffix("?")
        if m := re.fullmatch(r"(\d+)\*(.+)", kind):
            shape = f.SPEC["shapes"].get(m[2])
            return [({k: one(v) for k, v in shape.items()} if shape else one(m[2]))] * (min(int(m[1]), 8) if long else 1)
        if m := re.fullmatch(r"s(\d+)", kind):
            return "x" * int(m[1]) if long else "x"
        if m := re.fullmatch(r"i(\d+)-(\d+)", kind):
            return int(m[2] if long else m[1])
        return 1 if kind == "t" else True if kind == "b" else kind.split("|")[0]
    return {k: one(v) for k, v in fields.items()}


class BadPhone(Service):
    """A paired phone gone bad"""

    def again(self, p):
        p.again(json.loads(p.known.read_text())["port"])
        return p.wire

    def test_every_message_wrong(self):
        """Each field of each message: missing, of the wrong kind, too long. Every one ends the connection, none the service"""
        p = self.phone()
        p.pair(self.link())
        tried = 0
        for name, fields in f.SPEC["phone"].items():
            for field, kind in fields.items():
                good = sample(fields)
                bads = [{**good, field: [[]] if not re.match(r"\d+\*", kind) else "x"}, {**good, field: None}]
                if not kind.endswith("?"):
                    bads.append({k: v for k, v in good.items() if k != field})
                if m := re.match(r"s(\d+)", kind):
                    bads.append({**good, field: "x" * (int(m[1]) + 1)})
                if m := re.match(r"i(\d+)-(\d+)", kind):
                    bads += [{**good, field: int(m[2]) + 1}, {**good, field: -1}, {**good, field: 1.5}]
                if m := re.match(r"(\d+)\*", kind):
                    bads.append({**good, field: good[field] * (int(m[1]) + 1)})
                for bad in bads:
                    w = self.again(p)
                    w.say(name, **bad)
                    self.assertEqual(self.closed(w, wait=False), "bad-message", (name, field, str(bad)[:80]))
                    tried += 1
        self.assertGreater(tried, 300)
        self.assertIsNone(self.p.poll())
        self.assertEqual([n for n in CENTER.all if "connected" not in n["title"].lower() and "phone" not in n["title"].lower()], [])

    def test_every_message_out_of_turn(self):
        """Each message, well made but meaning nothing here, short and as long as it may be"""
        p = self.phone()
        p.pair(self.link())
        PHONE.SetFeature("clipboard", True)
        for long in (False, True):
            for name, fields in f.SPEC["phone"].items():
                if name == "unpair":
                    continue
                w = self.again(p)
                w.say(name, **sample(fields, long))
                w.say("state", battery=7, charging=False, system="android", release="16", can=[])
                time.sleep(0.02)
                self.assertIsNone(self.p.poll(), name)
                w.close()
        w = self.again(p)
        self.assertTrue(until(lambda: NOBODY.State()["connected"]))

    def test_broken_frames(self):
        p = self.phone()
        p.pair(self.link())
        for data in (struct.pack(">IB", 1, 1), struct.pack(">IB", f.LIMITS["frame"] + 1, 1), f.frame(b"{", 1), f.frame(b"{}", 9), f.frame(b"x", 3), f.frame(b"x" * 13, 2),
                     f.file_frame(1, 0, 0, b"x"), f.frame(b"\0" * 14 + b"x" * (f.LIMITS["fileChunk"] + 1), 3), f.frame(b'{"t":"pong","a":' + b"[" * 200000 + b"]" * 200000 + b"}"),
                     f.video_frame(1, 1, 8, 0, b"x")):
            w = self.again(p)
            w.raw(data)
            self.assertEqual(self.closed(w), "bad-message", data[:20])

    def test_flood(self):
        p = self.phone()
        p.pair(self.link())
        try:
            for i in range(1000):
                p.note(f"k{i}", "com.whatsapp", f"n{i}", "x")
        except (OSError, ssl.SSLError):
            pass
        self.closed(p.wire)
        shown = [n for n in CENTER.now.values() if n["title"].startswith("n")]
        self.assertLessEqual(len(shown), 100)
        self.assertLess(len([n for n in CENTER.all if n["title"].startswith("n") and "x-shelf-center-only" not in n["hints"]]), 12)   # banners

    def test_flood_of_confirmations(self):
        """They have a limit of their own: a fast file's worth is fine, more ends it"""
        p = self.paired()
        for i in range(600):
            p.wire.say("file.got", id=3, file=0, at=i)
        p.wire.say("state", battery=7, charging=False, system="android", release="16", can=[])
        self.assertTrue(until(lambda: PHONE.State().get("battery") == 7))
        try:
            for i in range(6000):
                p.wire.say("file.got", id=3, file=0, at=i)
        except (OSError, ssl.SSLError):
            pass
        self.assertTrue(until(lambda: not NOBODY.State()["connected"]))

    def test_doesnt_read(self):
        """A phone that never reads: what waits for it stays small"""
        p = self.phone()
        p.pair(self.link())
        for i in range(400):
            try:
                TEXTS.Threads(10, timeout=0.05)
            except Refused:
                pass
        rss = int(re.search(r"VmRSS:\s+(\d+)", Path(f"/proc/{self.pid}/status").read_text())[1])
        self.assertLess(rss, 600_000 if "ASAN_OPTIONS" in os.environ else 120_000)

    def test_answers_nobody_asked_for(self):
        p = self.paired()
        p.wire.say("sms.threads", re=5, threads=[], more=False)
        p.wire.say("done", re=77, ok=True)
        self.assertEqual(len(TEXTS.Threads(10)["threads"]), 4)

    def test_wrong_kind_of_answer(self):
        p = self.phone()
        p.pair(self.link())
        out = []

        def ask():
            try:
                out.append(TEXTS.Messages("1", 2**50, 10))
            except Refused as e:
                out.append(str(e))
        t = threading.Thread(target=ask)
        t.start()
        m = p.wire.want("sms.messages.get")
        p.wire.say("sms.threads", re=m["re"], threads=[], more=False)
        p.wire.say("sms.messages", re=m["re"], thread="2", messages=[], more=False)        # another conversation's
        p.wire.say("sms.messages", re=m["re"], thread="1", messages=[], more=False)
        t.join(5)
        self.assertEqual(out[0]["thread"], "1")


class Notes(Service):
    def test_notes(self):
        p = self.paired()
        p.note("a", "com.whatsapp", "Mara Lindholm\u202e", "See <b>this</b>\n<a href='http://x/'>x</a>", reply=True)
        n = until(lambda: CENTER.find(title="Mara Lindholm"))
        self.assertEqual((n["app"], n["body"]), ("WhatsApp", "See &lt;b&gt;this&lt;/b&gt;<br>&lt;a href='http://x/'&gt;x&lt;/a&gt;"))
        self.assertEqual((n["hints"]["desktop-entry"], n["hints"]["x-shelf-phone"], n["hints"]["x-shelf-phone-name"]), ("org.shelf.phone", "com.whatsapp", "Galaxy S23"))
        self.assertTrue(n["icon"].startswith(f"{self.home}/run/shelf-phone/"))
        self.assertEqual(Path(n["icon"]).read_bytes()[:4], b"\x89PNG")
        # the same one again, changed: no second one
        p.note("a", "com.whatsapp", "Mara Lindholm", "and this", reply=True)
        self.assertTrue(until(lambda: CENTER.find(body="and this")))
        self.assertEqual(CENTER.find(body="and this")["id"], n["id"])
        CENTER.reply(n["id"], "on my way")
        self.assertTrue(until(lambda: p.replies))
        self.assertEqual((p.replies, p.dismissed), ([("a", "on my way")], []))

    def test_dismissing_both_ways(self):
        p = self.paired()
        for k in "abc":
            p.note(k, "com.example.weather", f"T{k}", "x")
        self.assertTrue(until(lambda: CENTER.find(title="Tc")))
        CENTER.dismiss(CENTER.find(title="Ta")["id"])
        self.assertTrue(until(lambda: p.dismissed == ["a"]))
        p.wire.say("note.gone", key="b")
        self.assertTrue(until(lambda: not CENTER.find(title="Tb")))
        CENTER.press(CENTER.find(title="Tc")["id"], "default")       # opened here: it stays on the phone
        time.sleep(0.2)
        self.assertEqual(p.dismissed, ["a"])

    def test_old_and_quiet(self):
        p = self.paired()
        p.note("a", "com.example.bank", "Old", "x", old=True)
        p.note("b", "com.example.bank", "Quiet", "x", quiet=True)
        self.assertTrue(until(lambda: CENTER.find(title="Quiet")))
        self.assertTrue(CENTER.find(title="Old")["hints"]["x-shelf-center-only"])
        self.assertTrue(CENTER.find(title="Quiet")["hints"]["suppress-sound"])

    def test_switched_off(self):
        p = self.paired()
        p.note("a", "com.example.bank", "One", "x")
        self.assertTrue(until(lambda: CENTER.find(title="One")))
        PHONE.SetFeature("notifications", False)
        self.assertTrue(until(lambda: not CENTER.find(title="One")))
        p.note("b", "com.example.bank", "Two", "x")
        p.receive("1", "x")
        until(lambda: any(s[0] == "TextsChanged" for s in SIGNALS))
        self.assertIsNone(CENTER.find(title="Two"))
        self.assertIn("notifications=false", (self.home / "config/shelf/phone.conf").read_text())

    def test_calls(self):
        p = self.paired()
        p.call()
        n = until(lambda: CENTER.find(title="Mara Lindholm"))
        self.assertEqual(n["actions"], ["answer", "Answer", "decline", "Decline", "silence", "Silence"])
        CENTER.press(n["id"], "decline")
        self.assertTrue(until(lambda: p.calls_done == [("call-1", "decline")]))
        p.wire.say("call", id="call-2", state="ringing", when=1, can=[])
        n = until(lambda: CENTER.find(title="Unknown Caller"))
        self.assertEqual(n["actions"], [])
        p.wire.say("call", id="call-2", state="ended", when=1, can=[])
        self.assertTrue(until(lambda: not CENTER.find(title="Unknown Caller")))


class Texts(Service):
    def test_texts(self):
        p = self.paired()
        t = TEXTS.Threads(50)
        self.assertEqual(t["threads"][0]["who"][0]["name"], "Mara Lindholm")
        m = TEXTS.Messages("1", 2**50, 3)
        self.assertEqual(len(m["messages"]), 3)
        self.assertTrue(m["more"])
        TEXTS.SendText("id-1", "+1555", "hello there")
        TEXTS.SendText("id-1", "+1555", "hello there")                # the same once more: sent once
        self.assertEqual(p.sent, [("+1555", "hello there")])
        self.assertTrue(until(lambda: any(s[0] == "TextsChanged" for s in SIGNALS)))
        p.fail_sending = "no-service"
        self.refused(TEXTS.SendText, "id-2", "+1555", "x", why="no-service")
        self.refused(TEXTS.SendText, "id-3", "+1555", "x" * 1601, why="failed")
        self.refused(TEXTS.SendText, "id-3", "", "x", why="failed")
        PHONE.SetFeature("messages", False)
        self.refused(TEXTS.Threads, 5, why="off")
        # texts are in no signal and on no disk
        self.assertNotIn("hello", json.dumps(SIGNALS))
        for file in self.home.rglob("*"):
            if file.is_file() and "phones" not in file.parts:
                self.assertNotIn(b"hello there", file.read_bytes(), file)
                self.assertNotIn("Mara".encode(), file.read_bytes(), file)

    def test_phone_goes_away_meanwhile(self):
        p = self.phone()
        p.pair(self.link())
        out = []

        def ask():
            try:
                TEXTS.Threads(5)
            except Refused as e:
                out.append(str(e))
        t = threading.Thread(target=ask)
        t.start()
        p.wire.want("sms.threads.get")
        cut(p)
        t.join(5)
        self.assertEqual(out, ["gone"])
        self.refused(TEXTS.Threads, 5, why="gone")

    def test_a_name_alone_opens_nothing(self):
        """A program that holds the name of one of Shelf's apps, but isn't the one that was installed, gets no answer"""
        denied = "org.freedesktop.DBus.Error.AccessDenied"
        asks = {"shelf-phone": lambda: TEXTS.Threads(5), "shelf-shell": lambda: SHELL.Copied("x"), "shelf-finder": lambda: FINDER.SendFiles([])}
        for program, ask in asks.items():
            real = os.readlink(BIN / program)
            for other in ("/usr/bin/true", "/nowhere"):
                (BIN / program).unlink()
                (BIN / program).symlink_to(other)
                try:
                    with self.assertRaises(Refused) as e:
                        ask()
                    self.assertEqual(e.exception.name, denied, (program, other))
                finally:
                    (BIN / program).unlink()
                    (BIN / program).symlink_to(real)
            try:
                ask()
            except Refused as e:   # no phone is there; but it was let in
                self.assertNotEqual(e.name, denied, program)

    def test_only_for(self):
        """Other programs on the bus"""
        p = self.paired()
        denied = "org.freedesktop.DBus.Error.AccessDenied"
        for method, args in (("Threads", (5,)), ("Messages", ("1", 2**50, 5)), ("SendText", ("i", "+1", "x")), ("StartPairing", ()), ("Pairing", ()), ("StopPairing", ()), ("AnswerCode", ("1", True)),
                           ("Unpair", ()), ("SetFeature", ("files", False)), ("Quit", ()), ("SendFiles", (["/etc/hostname"],)), ("Transfers", ()), ("AnswerFiles", ((2), True)),
                           ("StopFiles", ((2),)), ("Copied", ("x",)), ("TakeClip", ()), ("SendPage", ("https://example.com/", "")), ("Ring", (True,)), ("Scan", ())):
            for who in {NOBODY, {"Threads": PHONE, "Messages": PHONE, "SendText": SHELL, "Copied": PHONE, "TakeClip": PHONE}.get(method, TEXTS)}:
                with self.subTest(call=method):
                    self.refused(getattr(who, method), *args, name=denied)
        self.assertEqual((p.sent, p.rings, p.clips), ([], [], []))


class Things(Service):
    def test_clipboard(self):
        p = self.paired()
        SHELL.Copied("before it is on")
        p.wire.say("clip", text="not wanted")
        PHONE.SetFeature("clipboard", True)
        self.assertTrue(until(lambda: "clipboard" in p.pc_can))
        SHELL.Copied("from the desk")
        self.assertTrue(until(lambda: p.clips))
        self.assertEqual(p.clips, ["from the desk"])
        p.wire.say("clip", text="from the phone")
        self.assertTrue(until(lambda: ("ClipArrived", []) in SIGNALS))
        self.assertEqual(str(SHELL.TakeClip()), "from the phone")
        self.assertEqual(str(SHELL.TakeClip()), "")
        SHELL.Copied("from the phone")                # the shell hears of its own copy: no echo
        time.sleep(0.2)
        self.assertEqual(p.clips, ["from the desk"])
        self.assertNotIn("from the", json.dumps(SIGNALS))

    def test_pages(self):
        p = self.paired()
        p.wire.say("page", url="https://example.com/a?b", title="A page")
        n = until(lambda: CENTER.find(title="A page"))
        self.assertEqual((n["hints"]["x-shelf-phone-open"], n["body"]), ("page:https://example.com/a?b", "Open example.com"))
        count = len(CENTER.all)
        for bad in ("file:///etc/passwd", "javascript:alert(1)", "https://u:p@example.com/", "https://exämple.com/", "https://a b/", "smb://x/"):
            p.wire.say("page", url=bad)
        PHONE.Ring(True)
        self.assertTrue(until(lambda: NOBODY.State()["ringing"]))
        self.assertEqual(len(CENTER.all), count)
        PHONE.SendPage("https://example.org/", "T")
        self.assertTrue(until(lambda: p.pages == ["https://example.org/"]))
        self.refused(PHONE.SendPage, "file:///etc/passwd", "")

    def player(self, prop):
        return call(LISTEN, "org.mpris.MediaPlayer2.shelfphone", "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get", "(ss)", ("org.mpris.MediaPlayer2.Player", prop))

    def test_media(self):
        p = self.paired()
        name = "org.mpris.MediaPlayer2.shelfphone"
        self.assertFalse(has(name))
        p.play()
        self.assertTrue(until(lambda: has(name)))
        m = until(lambda: (lambda d: d if "mpris:artUrl" in d else None)(self.player("Metadata")))
        self.assertEqual((str(m["xesam:title"]), str(m["xesam:artist"][0]), int(m["mpris:length"])), ("Paper Boats", "The Invented", 200000000))
        self.assertTrue(Path(str(m["mpris:artUrl"])[7:]).is_file())
        self.assertEqual(str(self.player("PlaybackStatus")), "Playing")
        for method, signature, args in (("PlayPause", "()", ()), ("Next", "()", ()), ("Seek", "(x)", (5_000_000,))):
            call(LISTEN, name, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", method, signature, args)
        self.assertTrue(until(lambda: len(p.media_asked) == 3))
        self.assertEqual([x[1] for x in p.media_asked], ["pause", "next", "seek"])
        p.wire.say("media.gone", id="player-1")
        self.assertTrue(until(lambda: not has(name)))

    def test_phone_leaves(self):
        p = self.paired()
        p.play()
        p.call()
        self.assertTrue(until(lambda: CENTER.find(title="Mara Lindholm")))
        cut(p)
        self.assertTrue(until(lambda: not has("org.mpris.MediaPlayer2.shelfphone")))
        self.assertTrue(until(lambda: not CENTER.find(title="Mara Lindholm")))
        self.assertNotIn("battery", NOBODY.State())


class Files(Service):
    @property
    def down(self):
        return self.home / "Downloads"

    def visible(self):
        return sorted(x.name for x in self.down.iterdir())

    def test_vectors(self):
        """The receiver's half as vectors.json has it for the phone, with the numbers of the other side"""
        vectors = json.loads((ROOT / "apps/phone/tests/vectors.json").read_text())["transfers"]
        p = self.phone()
        p.pair(self.link())
        for v in vectors:
            shift = 1 if v["me"] == "phone" else 0

            def turned(m):
                return {**m, "id": m["id"] + shift} if "id" in m else m
            cut(p)
            until(lambda: not NOBODY.State()["connected"])
            p.again(json.loads(p.known.read_text())["port"])
            w = p.wire
            w.want("state")
            bad = False
            for s in v["steps"]:
                if "message" in s:
                    m = turned(s["message"])
                    w.say(**m)
                elif "piece" in s:
                    offer, file, at, size = s["piece"]
                    w.raw(f.file_frame(offer + shift, file, at, b"a" * size))
                else:
                    i = s.get("yes", s.get("no")) + shift
                    self.assertTrue(until(lambda: any(x["id"] == i for x in PHONE.Transfers()["list"])), v["about"])
                    PHONE.AnswerFiles((i), "yes" in s)
                if s.get("bad"):
                    self.assertEqual(self.closed(w), "bad-message", v["about"])
                    bad = True
                    break
                for want in s["answers"]:
                    self.assertEqual(w.hear(5), turned(want), v["about"])
            if not bad:
                w.sock.settimeout(0.15)
                with self.assertRaises(TimeoutError, msg=v["about"]):
                    print(v["about"], w.hear(0.15))
            names = sorted(d["name"] for d in v["done"])
            self.assertEqual(sorted(re.sub(r" \d+(?=\.)", "", n) for n in self.visible() if not n.startswith(".")), names, v["about"])
            PHONE.SetFeature("files", False)           # clears what was left over
            PHONE.SetFeature("files", True)
            self.assertEqual([n for n in self.visible() if n.startswith(".")], [], v["about"])
            for x in self.down.iterdir():
                x.unlink()

    def test_receive(self):
        (self.down / "Beach.jpg").write_text("mine")
        p = self.paired()
        big = os.urandom(3_500_000)
        p.out.offer([("Beach.jpg", b"new"), ("../../.bashrc", big), ("run.sh", b"#!/bin/sh\n")])
        n = until(lambda: CENTER.find(title="“Galaxy S23” would like to share 3 files"))
        self.assertEqual(n["actions"][::2], ["accept", "decline"])
        self.assertEqual(n["timeout"], 0)
        time.sleep(0.2)
        self.assertEqual(self.visible(), ["Beach.jpg"])              # not one byte before yes
        CENTER.press(n["id"], "accept")
        done = until(lambda: CENTER.find(title="3 files are in Downloads"), 20)
        self.assertTrue(done)
        self.assertEqual(self.visible(), ["Beach 2.jpg", "Beach.jpg", "bashrc", "run.sh"])
        self.assertEqual((self.down / "Beach.jpg").read_text(), "mine")
        self.assertEqual((self.down / "bashrc").read_bytes(), big)
        self.assertFalse((self.down / "run.sh").stat().st_mode & 0o111)
        try:
            self.assertEqual(os.getxattr(self.down / "run.sh", "user.xdg.origin.url"), b"phone:Galaxy%20S23")
        except OSError as e:
            self.assertEqual(e.errno, 95)                            # a file system without them
        self.assertEqual(done["hints"]["x-shelf-phone-open"], "downloads")
        self.assertEqual(PHONE.Transfers()["list"], [])

    def test_never_seen_half(self):
        """Whoever watches Downloads (the Dock's stack, Finder) sees a file under its name only when it is whole"""
        p, data, seen, stop = self.paired(), os.urandom(12_000_000), set(), threading.Event()

        def watch():
            while not stop.is_set():
                for x in self.down.iterdir():
                    seen.add((x.name.startswith("."), x.name if not x.name.startswith(".") else "", x.name.startswith(".") or x.stat().st_size))
        t = threading.Thread(target=watch)
        t.start()
        p.out.offer([("Beach.jpg", data)])
        CENTER.press(until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))["id"], "accept")
        self.assertTrue(until(lambda: (self.down / "Beach.jpg").exists(), 20), (PHONE.Transfers(), [n["title"] for n in CENTER.all], p.ended, p.out.open.keys(), p.out.ended, [(x.name, x.stat().st_size) for x in self.down.iterdir()]))
        time.sleep(0.1)
        stop.set()
        t.join()
        self.assertEqual(seen, {(True, "", True), (False, "Beach.jpg", len(data))})

    def test_declined_and_links(self):
        outside = self.home / "outside"
        outside.write_text("safe")
        (self.down / "a.txt").symlink_to(outside)
        p = self.paired()
        i = p.out.offer([("a.txt", b"evil")])
        n = until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))
        CENTER.press(n["id"], "decline")
        self.assertTrue(until(lambda: p.out.ended.get(i) == "declined"))
        p.out.offer([("a.txt", b"evil")])
        n = until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))
        CENTER.press(n["id"], "accept")
        self.assertTrue(until(lambda: CENTER.find(title="“a 2.txt” is in Downloads")))
        self.assertEqual(outside.read_text(), "safe")

    def test_break_and_go_on(self):
        p = self.paired()
        data = os.urandom(6_000_000)
        raw = p.wire.raw
        sent = [0]

        def slow(d):
            sent[0] += len(d)
            if sent[0] > 2_500_000:
                cut(p)
                raise OSError("gone")
            raw(d)
        p.out.raw = slow
        p.out.offer([("film.bin", data)])
        n = until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))
        CENTER.press(n["id"], "accept")
        self.assertTrue(until(lambda: PHONE.Transfers()["list"] and PHONE.Transfers()["list"][0]["state"] == "paused", 15))
        p.thread.join(5)
        p.again(json.loads(p.known.read_text())["port"])
        p.start()
        for i in p.out.open:
            p.wire.say("file.resume", id=i)
        self.assertTrue(until(lambda: (self.down / "film.bin").exists(), 20), CENTER.all[-1])
        self.assertEqual((self.down / "film.bin").read_bytes(), data)

    def test_no_room(self):
        p = self.paired()
        i = 4
        p.wire.say("file.offer", id=i, **{"for": "files"}, files=[{"name": "huge", "size": 2**40}])
        n = until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))
        CENTER.press(n["id"], "accept")
        self.assertTrue(until(lambda: CENTER.find(title="The files couldn't be received")))
        self.assertEqual(self.visible(), [])

    def test_scan_only_when_asked(self):
        p = self.paired()
        p.out.offer([("x.pdf", b"x")], "scan")
        self.assertTrue(until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file")))
        PHONE.Scan()
        self.assertTrue(until(lambda: (self.down / "Scan.pdf").exists()))

    def test_send(self):
        src = self.home / "src"
        src.mkdir()
        big = os.urandom(5_000_000)
        for name, data in (("Täst.bin", big), ("empty", b""), ("c.txt", b"c")):
            (src / name).write_bytes(data)
        p = self.paired()
        FINDER.SendFiles([str(src / n) for n in ("Täst.bin", "empty", "c.txt")])
        self.assertTrue(until(lambda: len(p.files.done) == 3, 20))
        self.assertEqual(p.files.done, [("Täst.bin", big), ("empty", b""), ("c.txt", b"c")])
        self.assertTrue(until(lambda: CENTER.find(title="3 files were sent")))
        self.assertTrue(until(lambda: PHONE.Transfers()["list"] == []))
        os.mkfifo(src / "pipe")
        for path, why in ((str(src), "folder"), (str(src / "none"), "unreadable"), (str(src / "pipe"), "unreadable"), ("/dev/zero", "unreadable"), ("src/c.txt", "unreadable")):
            self.refused(FINDER.SendFiles, [path], why=why)
        self.refused(FINDER.SendFiles, [], why="none")
        p.accept = False
        FINDER.SendFiles([str(src / "c.txt")])
        self.assertTrue(until(lambda: CENTER.find(title="The files weren't sent")))

    def test_send_over_a_break(self):
        src = self.home / "big.bin"
        data = os.urandom(8_000_000)
        src.write_bytes(data)
        p = self.paired()
        hear, got = p.files.data, [0]

        def breaks(head, piece):
            got[0] += len(piece)
            if got[0] > 3_000_000 and not p.cut:
                p.cut = True
                cut(p)
                raise EOFError("cut")
            return hear(head, piece)
        p.cut, p.files.data = False, breaks
        FINDER.SendFiles([str(src)])
        self.assertTrue(until(lambda: p.cut, 20))
        p.thread.join(5)
        self.assertTrue(until(lambda: not NOBODY.State()["connected"]))
        p.again(json.loads(p.known.read_text())["port"])
        p.start()
        self.assertTrue(until(lambda: p.files.done, 20))
        self.assertEqual(hashlib.sha256(p.files.done[0][1]).digest(), hashlib.sha256(data).digest())
        self.assertTrue(until(lambda: CENTER.find(title="“big.bin” was sent")))

    def test_send_what_changes(self):
        src = self.home / "log.bin"
        src.write_bytes(os.urandom(4_000_000))
        p = self.paired()
        p.accept = None
        FINDER.SendFiles([str(src)])
        self.assertTrue(until(lambda: p.files.open))
        with open(src, "ab") as more:
            more.write(b"more")
        i = next(iter(p.files.open))
        p._tell(p.files.answer(i, True))
        self.assertTrue(until(lambda: CENTER.find(body="A file changed while it was being sent."), 15))
        self.assertEqual(p.files.done, [])

    def test_lying_receiver(self):
        src = self.home / "a.bin"
        src.write_bytes(b"x" * 100000)
        for answer in ({"t": "file.answer", "file": 0, "at": 5}, {"t": "file.answer", "file": 1, "at": 0}, {"t": "file.got", "file": 0, "at": 0}):
            p = self.phone("liar")
            p.pair(self.link()) if not p.known.exists() else p.again(json.loads(p.known.read_text())["port"])
            self.assertTrue(until(lambda: "files" in NOBODY.State()["can"]))
            FINDER.SendFiles([str(src)])
            m = p.wire.want("file.offer")
            p.wire.say(**answer, id=m["id"])
            self.assertEqual(self.closed(p.wire), "bad-message", answer)

    def test_text_beside_a_film(self):
        """A text waits for a piece of the file, not for the file"""
        src = self.home / "film.bin"
        src.write_bytes(bytes(60_000_000))
        p = self.paired()
        slow = p.files.data
        p.files.data = lambda h, d: (time.sleep(0.004), slow(h, d))[1]
        FINDER.SendFiles([str(src)])
        self.assertTrue(until(lambda: p.files.open and len(next(iter(p.files.open.values()))["data"]) > 2_000_000, 20))
        began = time.monotonic()
        TEXTS.Threads(5)
        self.assertLess(time.monotonic() - began, 1.5)
        PHONE.StopFiles((PHONE.Transfers()["list"][0]["id"]))
        self.assertTrue(until(lambda: not p.files.open))


class Screen(Service):
    """The phone's screen on its way to a window; the pictures are any bytes here (decode.py has real ones)"""
    def window(self, what="screen", side="", most=1600):
        con = WINDOWS.get("org.shelf.PhoneScreen") or WINDOWS.setdefault("org.shelf.PhoneScreen", bus("org.shelf.PhoneScreen"))
        try:
            out, fds = con.call_with_unix_fd_list_sync("org.shelf.Phone1", "/Phone", "org.shelf.Phone1", "StartVideo", GLib.Variant("(ssi)", (what, side, most)), None, 0, 5000, None, None)
        except GLib.Error as e:
            raise Refused(e) from None
        s = socket.socket(fileno=fds.steal_fds()[out.unpack()[0]])
        s.settimeout(5)
        return s

    def get(self, s):
        def exactly(n):
            out = b""
            while len(out) < n:
                got = s.recv(n - len(out))
                if not got:
                    raise EOFError
                out += got
            return out
        size, kind = struct.unpack(">IB", exactly(5))
        data = exactly(size - 1)
        return json.loads(data) if kind == 1 else (*struct.unpack(">IB", data[:5]), data[5:])

    def say(self, s, name, **fields):
        s.sendall(f.frame(json.dumps({"t": name, **fields}).encode()))

    def running(self):
        p = self.phone()
        p.pair(self.link())
        p.wire.say("state", battery=50, charging=False, system="android", release="16", can=["screen", "screen.control"])
        self.assertTrue(until(lambda: "screen" in PHONE.State()["can"]))
        s = self.window()
        m = p.wire.want("video.start")
        p.wire.say("done", re=m["re"], ok=True)
        p.wire.say("video.on", id=m["id"], what="screen", width=720, height=1560, turn=0)
        self.assertEqual(self.get(s), {"t": "on", "width": 720, "height": 1560, "turn": 0})
        return p, s, m["id"]

    def test_film(self):
        p = self.paired()
        p.movie = (720, 1560, [(f.CONFIG, b"c" * 30), (f.KEY, b"k" * 100_000)] + [(0, bytes([i]) * 5000) for i in range(20)])
        p.can = [*p.can, "screen", "screen.control"] if "screen" not in p.can else p.can
        p.wire.say("state", battery=50, charging=False, system="android", release="16", can=p.can)
        self.assertTrue(until(lambda: "screen" in PHONE.State()["can"]))
        s = self.window()
        self.assertEqual(self.get(s)["t"], "on")
        for i in range(100):
            number, flags, data = self.get(s)
            self.assertEqual((number, flags, data), (i + 1, *p.movie[2][i % 22]))
            self.say(s, "video.shown", picture=number)
        self.say(s, "input.stroke", stroke=1, points=[{"x": 5, "y": 7, "at": 0}, {"x": 70000, "y": -3, "at": 20}], last=False)
        self.say(s, "input.stroke", stroke=1, points=[{"x": 9, "y": 9, "at": 30}], last=True)
        self.say(s, "input.key", what="home")
        self.say(s, "input.text", text="hello")
        self.say(s, "input.key", what="reboot")
        self.say(s, "sms.send", to="+1555", text="no")        # nothing else goes this way
        self.assertTrue(until(lambda: len(p.inputs) >= 3))
        points = [q for m in p.inputs if m["t"] == "input.stroke" for q in m["points"]]
        self.assertEqual(points, [{"x": 5, "y": 7, "at": 0}, {"x": 65535, "y": 0, "at": 20}, {"x": 9, "y": 9, "at": 30}])
        self.assertEqual([m["last"] for m in p.inputs if m["t"] == "input.stroke"][-1], True)
        self.assertEqual([(m["t"], m.get("what") or m.get("text")) for m in p.inputs if m["t"] != "input.stroke"], [("input.key", "home"), ("input.text", "hello")])
        self.assertEqual(p.sent, [])
        s.close()
        self.assertTrue(until(lambda: p.video is None))

    def test_who_and_when(self):
        p = self.paired()
        self.refused(self.window, "microphone", why="off")
        self.refused(self.window, "camera", "back", name="org.freedesktop.DBus.Error.AccessDenied")      # another window's
        PHONE.SetFeature("screen", False)
        self.refused(self.window, why="off")
        self.assertNotIn("screen", until(lambda: p.pc_can))
        with self.assertRaises(GLib.Error) as e:
            PHONE.b.call_sync("org.shelf.Phone1", "/Phone", "org.shelf.Phone1", "StartVideo", GLib.Variant("(ssi)", ("screen", "", 800)), None, 0, 5000, None)
        self.assertIn("AccessDenied", Gio.DBusError.get_remote_error(e.exception))

    def test_refused_and_stopped(self):
        p, s, i = self.running()
        p.wire.say("video.stop", id=i, why="locked")
        self.assertEqual(self.get(s), {"t": "end", "why": "locked"})
        s = self.window()
        m = p.wire.want("video.start")
        p.wire.say("done", re=m["re"], ok=False, why="refused")
        self.assertEqual(self.get(s), {"t": "end", "why": "refused"})
        s = self.window()
        p.wire.want("video.start")
        cut(p)
        self.assertEqual(self.get(s), {"t": "end", "why": "gone"})

    def test_one_at_a_time(self):
        p, s, i = self.running()
        self.window()
        self.assertEqual(p.wire.want("video.stop")["id"], i)
        self.assertEqual(self.get(s)["why"], "stopped")

    def test_lies(self):
        """Pictures that can't be end the connection; those of a video that is over are only counted"""
        big = b"x" * f.LIMITS["videoChunk"]
        for frames in ([(0, 5, 1 | 4, b"a"), (0, 5, 4, b"a")], [(0, 5, 1 | 4, b"a"), (0, 4, 4, b"a")], [(0, 5, 1, b"a"), (0, 6, 4, b"a")], [(0, 5, 1, b"a"), (0, 5, 4, b"a")],
                       [(0, 5, 1, big)] * (f.LIMITS["videoPicture"] // len(big) + 1), [(0, 5, 8, b"a")], [(7, n, 1 | 4, big) for n in range(400)]):
            p, s, i = self.running()
            try:
                for video, n, flags, data in frames:
                    p.wire.raw(f.video_frame(i + video, n, flags, 0, data))
            except (OSError, ssl.SSLError):
                pass
            self.assertEqual(self.closed(p.wire), "bad-message", str(frames)[:60])
            PHONE.Unpair()
            (self.home / "phones/phone/known.json").unlink(missing_ok=True)
        p, s, i = self.running()
        p.wire.raw(f.video_frame(i + 1, 1, 1 | 4, 0, b"a"))     # another one's
        p.wire.say("video.on", id=i, what="camera", width=720, height=1560, turn=0)
        self.assertEqual(self.closed(p.wire), "bad-message")

    def test_pictures_before_their_size(self):
        p = self.phone()
        p.pair(self.link())
        p.wire.say("state", battery=50, charging=False, system="android", release="16", can=["screen"])
        self.assertTrue(until(lambda: "screen" in PHONE.State()["can"]))
        s = self.window()
        m = p.wire.want("video.start")
        p.wire.raw(f.video_frame(m["id"], 1, 1 | 4, 0, b"a"))
        self.assertEqual(self.closed(p.wire), "bad-message")
        s.close()

    def test_window_hangs(self):
        """A window that doesn't read: pictures are left out, a new one that needs no other is asked for, and the memory stays small"""
        p, s, i = self.running()
        p.wire.raw(f.video_frame(i, 1, 1 | 4, 0, b"a"))
        piece = b"x" * f.LIMITS["videoChunk"]
        for n in range(2, 300):
            p.wire.raw(f.video_frame(i, n, 4, 0, piece))
            time.sleep(0.009)
        self.assertEqual(p.wire.want("video.key")["id"], i)
        self.assertLess(int(re.search(r"VmRSS:\s+(\d+)", Path(f"/proc/{self.pid}/status").read_text())[1]), 600_000 if "ASAN_OPTIONS" in os.environ else 120_000)


class Off(Service):
    def test_logout(self):
        """SIGTERM: the phone hears it, and nothing half done stays"""
        p = self.paired()
        p.out.raw = lambda d: p.wire.raw(d) if p.out.open and next(iter(p.out.open.values()))["at"] < 500_000 else None
        p.out.offer([("film.bin", bytes(3_000_000))])
        n = until(lambda: CENTER.find(title="“Galaxy S23” would like to share a file"))
        CENTER.press(n["id"], "accept")
        down = self.home / "Downloads"
        self.assertTrue(until(lambda: list(down.iterdir())))
        self.end_link()
        self.assertEqual(list(down.iterdir()), [])
        self.assertTrue(until(lambda: p.ended))
        self.assertEqual(p.ended, "off")
        self.assertEqual(list((self.home / "run").iterdir()), [])

    def test_quit(self):
        p = self.paired()
        PHONE.Quit()
        self.assertTrue(until(lambda: p.ended))
        self.assertEqual(self.p.wait(5), 0)
        self.assertTrue(p.known.exists())             # switched off, not unpaired


if __name__ == "__main__":
    unittest.main(verbosity=1)
