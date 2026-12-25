"""Countdown timers go by the boot clock, which runs on while the computer sleeps (asyncio.sleep stands still)."""
import asyncio
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from shelf_agent import tools


class Notes:
    def __init__(self):
        self.got = []

    async def notify(self, title, body):
        self.got.append((title, body))


@unittest.skipUnless(hasattr(os, "timerfd_create"), "needs Python 3.13")
class Sleep(unittest.TestCase):
    def test_rings_once_and_cleans_up(self):
        async def go():
            n = Notes()
            t = tools.Timers(n)
            fds = len(os.listdir("/proc/self/fd"))
            t.start(1, "eggs")
            await asyncio.sleep(0.5)
            self.assertEqual(n.got, [])
            await asyncio.sleep(0.8)
            self.assertEqual(len(n.got), 1)
            self.assertIn("eggs", n.got[0][1])
            self.assertEqual((t.tasks, len(os.listdir("/proc/self/fd"))), ({}, fds))
        asyncio.run(go())

    def test_cancel_closes_the_clock(self):
        async def go():
            n = Notes()
            t = tools.Timers(n)
            fds = len(os.listdir("/proc/self/fd"))
            tid = t.start(1)
            await asyncio.sleep(0.05)
            self.assertTrue(t.cancel(tid))
            await asyncio.sleep(1.2)
            self.assertEqual((n.got, len(os.listdir("/proc/self/fd"))), ([], fds))
        asyncio.run(go())

    def test_uses_the_clock_that_runs_during_sleep(self):
        real, clocks = os.timerfd_create, []
        with mock.patch.object(os, "timerfd_create", lambda c, **k: clocks.append(c) or real(c, **k)):
            asyncio.run(tools.wait_through_sleep(0.01))
        self.assertEqual(clocks, [time.CLOCK_BOOTTIME])


SERVER = """
import sys, dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
class N(dbus.service.Object):
    @dbus.service.method("org.freedesktop.Notifications", in_signature="susssasa{sv}i", out_signature="u")
    def Notify(self, app, replaces, icon, title, body, actions, hints, expires):
        open(sys.argv[1], "a").write(body + "\\n")
        return 1
name = dbus.service.BusName("org.freedesktop.Notifications", bus)
N(bus, "/org/freedesktop/Notifications")
GLib.MainLoop().run()
"""
CLIENT = """
import asyncio, subprocess, sys
from shelf_agent.system import Executor
async def go():
    e = Executor()
    late = asyncio.gather(e.notify("Timer", "- laundry is up"), e.notify("Timer", 'say "hi" is up'))
    await asyncio.sleep(3)                     # the shell restarts just now
    server = subprocess.Popen([sys.executable, "-c", sys.argv[1], sys.argv[2]])
    try:
        print([r.code for r in await asyncio.wait_for(late, 40)])
        await asyncio.sleep(2)
    finally:
        server.kill()
asyncio.run(go())
"""


@unittest.skipUnless(shutil.which("dbus-run-session") and shutil.which("gdbus"), "needs dbus-run-session and gdbus")
class Delivery(unittest.TestCase):
    def test_waits_for_a_shell_that_restarts_and_rings_once(self):
        try:
            import dbus.service, gi  # noqa: F401, E401
        except ImportError:
            self.skipTest("needs python-dbus and python-gobject")
        with tempfile.TemporaryDirectory() as d:
            # no activation: the real bus has Plasma's helper that waits for the name, a private one has not
            conf = Path(d, "bus.conf")
            conf.write_text(f"<busconfig><type>session</type><listen>unix:tmpdir={d}</listen><policy context='default'>"
                            "<allow send_destination='*' eavesdrop='true'/><allow eavesdrop='true'/><allow own='*'/></policy></busconfig>")
            got = Path(d, "got")
            env = {**os.environ, "PYTHONPATH": str(Path(__file__).resolve().parents[1]), "PYTHONDONTWRITEBYTECODE": "1"}
            p = subprocess.run(["dbus-run-session", f"--config-file={conf}", "--", sys.executable, "-c", CLIENT, SERVER, str(got)],
                               env=env, capture_output=True, text=True, timeout=90)
            self.assertIn("[0, 0]", p.stdout, p.stderr)
            self.assertEqual(sorted(got.read_text().splitlines()), ["- laundry is up", 'say "hi" is up'])


if __name__ == "__main__":
    unittest.main()
