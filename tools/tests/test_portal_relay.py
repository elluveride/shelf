"""portal/shelf-portal-relay: the portal fail-safe forwards calls (with a{sv} bodies, errors and Request.Close) to
another backend unchanged. Runs in a private dbus-run-session with a fake target backend; never the session bus."""
import os
import shutil
import subprocess
import sys
import textwrap
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
RELAY = REPO / "portal" / "shelf-portal-relay"

HELPER = textwrap.dedent(r'''
    import asyncio, os, subprocess, sys
    from dbus_next import Variant, Message, MessageType
    from dbus_next.aio import MessageBus
    from dbus_next.service import ServiceInterface, method

    closed = []

    class FileChooser(ServiceInterface):
        def __init__(self):
            super().__init__("org.freedesktop.impl.portal.FileChooser")

        @method()
        def OpenFile(self, handle: "o", app_id: "s", parent: "s", title: "s", options: "a{sv}") -> "ua{sv}":
            if title == "fail":
                from dbus_next.errors import DBusError
                raise DBusError("org.freedesktop.portal.Error.Failed", "backend said no")
            return [0, {"uris": Variant("as", ["file:///tmp/" + title]),
                        "echo": Variant("s", options["accept_label"].value)}]

    class Request(ServiceInterface):
        def __init__(self):
            super().__init__("org.freedesktop.impl.portal.Request")

        @method()
        def Close(self):
            closed.append(True)

    async def main():
        target = await MessageBus().connect()
        target.export("/org/freedesktop/portal/desktop", FileChooser())
        target.export("/org/freedesktop/portal/desktop/request/1_1/t", Request())
        await target.request_name("org.shelf.test.target")
        relay = subprocess.Popen([sys.executable, os.environ["RELAY"], "--name", "org.shelf.test.relay",
                                  "--target", "org.shelf.test.target"])
        client = await MessageBus().connect()
        for _ in range(100):
            r = await client.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus",
                                          interface="org.freedesktop.DBus", member="NameHasOwner", signature="s",
                                          body=["org.shelf.test.relay"]))
            if r.body[0]:
                break
            await asyncio.sleep(0.05)
        def call(member, iface, path, sig, body):
            return client.call(Message(destination="org.shelf.test.relay", path=path, interface=iface,
                                       member=member, signature=sig, body=body))
        ok = await call("OpenFile", "org.freedesktop.impl.portal.FileChooser", "/org/freedesktop/portal/desktop",
                        "osssa{sv}", ["/org/freedesktop/portal/desktop/request/1_1/t", "org.app", "", "a.png",
                                      {"accept_label": Variant("s", "Open")}])
        print("ok", ok.message_type.name, ok.body[0], ok.body[1]["uris"].value, ok.body[1]["echo"].value)
        err = await call("OpenFile", "org.freedesktop.impl.portal.FileChooser", "/org/freedesktop/portal/desktop",
                         "osssa{sv}", ["/org/freedesktop/portal/desktop/request/1_1/t", "org.app", "", "fail", {}])
        print("err", err.message_type.name, err.error_name, err.body[0])
        await call("Close", "org.freedesktop.impl.portal.Request", "/org/freedesktop/portal/desktop/request/1_1/t", "", [])
        print("closed", len(closed))
        relay.terminate(); relay.wait()

    asyncio.run(main())
''')


@unittest.skipUnless(shutil.which("dbus-run-session"), "needs dbus-run-session")
class Relay(unittest.TestCase):
    def setUp(self):
        try:
            import dbus_next  # noqa: F401
        except ImportError:
            self.skipTest("needs python-dbus-next")

    def test_forwards_replies_errors_and_close(self):
        env = dict(os.environ, RELAY=str(RELAY))
        env.pop("DBUS_SESSION_BUS_ADDRESS", None)   # private bus only
        out = subprocess.run(["dbus-run-session", f"--config-file={Path(__file__).resolve().parents[1] / 'dev/bare-bus.conf'}", "--", sys.executable, "-c", HELPER], env=env,
                             capture_output=True, text=True, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr)
        lines = out.stdout.splitlines()
        self.assertIn("ok METHOD_RETURN 0 ['file:///tmp/a.png'] Open", lines)
        self.assertIn("err ERROR org.freedesktop.portal.Error.Failed backend said no", lines)
        self.assertIn("closed 1", lines)

    def test_is_installed_and_wired_as_the_backends_fallback(self):
        unit = (REPO / "portal" / "xdg-desktop-portal-shelf.service.in").read_text(encoding="utf-8")
        self.assertIn("OnFailure=xdg-desktop-portal-shelf-relay.service", unit)
        self.assertIn("RestartPreventExitStatus=3", unit)
        self.assertIn("RestartMode=direct", unit)
        relay = (REPO / "portal" / "xdg-desktop-portal-shelf-relay.service.in").read_text(encoding="utf-8")
        self.assertNotIn("BusName=", relay)   # systemd refuses a second unit with the backend's BusName
        self.assertIn("ExecStart=@KDE_INSTALL_FULL_LIBDIR@/shelf-portal-relay", relay)
        self.assertTrue(os.access(RELAY, os.X_OK))
        main = (REPO / "portal" / "src" / "main.cpp").read_text(encoding="utf-8")
        self.assertIn("return 3;", main)


if __name__ == "__main__":
    unittest.main()
