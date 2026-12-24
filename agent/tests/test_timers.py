"""Countdown timers go by the boot clock, which runs on while the computer sleeps (asyncio.sleep stands still)."""
import asyncio
import os
import time
import unittest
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


if __name__ == "__main__":
    unittest.main()
