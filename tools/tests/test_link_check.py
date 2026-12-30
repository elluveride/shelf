"""session/shelf-link-check: a DisplayPort screen that stays black at the login is connected again, and one with a picture is left alone."""
import contextlib
import importlib.util
import io
import unittest
from importlib.machinery import SourceFileLoader
from pathlib import Path

PATH = Path(__file__).resolve().parents[2] / "session/shelf-link-check"
spec = importlib.util.spec_from_loader("linkcheck", SourceFileLoader("linkcheck", str(PATH)))
lc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lc)


def line(at, nr=4, bw=540000):
    # as nouveau wrote it on 30 December 2026
    return (f"[{at:12.6f}] pc kernel: nouveau 0000:01:00.0: drm: [DRM/00000009:kmsOutp] [DP_TRAIN retrain:0 mst:0 lttprs:0 post_lt_adj:0 "
            f"nr:{nr} bw:{bw}] (ret:-5)\n")


def screen(name="DP-1", current="2", **more):
    size = {"width": 1920, "height": 1080}
    modes = [{"id": i, "size": size, "refreshRate": hz} for i, hz in (("1", 60), ("2", 239.76), ("3", 144.0), ("4", 119.98))]
    modes.append({"id": "9", "size": {"width": 1280, "height": 1024}, "refreshRate": 75.03})
    return {"name": name, "connected": True, "enabled": True, "currentModeId": current, "modes": modes, **more}


class Fake:
    """A screen whose link fails `bad` more times at the full rate"""
    def __init__(self, log="", outputs=None, bad=0, started=46.0):
        self.text, self.outputs, self.bad, self.start = log, outputs or [screen()], bad, started
        self.clock, self.modes, self.told = 60.0, [], []

    def log(self): return self.text
    def started(self): return self.start
    def now(self): return self.clock
    def state(self): return {"outputs": self.outputs}
    def tell(self, title, text): self.told.append(title)

    def set_mode(self, output, mode):
        self.clock += 1
        self.modes.append((output["name"], mode["id"]))
        if mode["id"] == "2" and self.bad:
            self.bad -= 1
            self.text += line(self.clock)
        self.clock += 2


def run(fake, *args):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        lc.main(list(args), fake)
    return out.getvalue()


class LinkCheck(unittest.TestCase):
    def test_black_screen_is_connected_again(self):
        f = Fake(line(1.2) + line(46.8))
        self.assertIn("connected again at 240 Hz, try 1", run(f))
        self.assertEqual(f.modes, [("DP-1", "4"), ("DP-1", "2")])
        self.assertEqual(f.told, [])

    def test_a_failure_before_kwin_is_no_reason(self):
        f = Fake(line(1.2))
        run(f)
        self.assertEqual(f.modes, [])

    def test_no_failure_asks_nobody(self):
        f = Fake()
        f.state = lambda: self.fail("asked for the screens")
        run(f)

    def test_tries_again_and_then_keeps_the_lower_rate(self):
        f = Fake(line(46.8), bad=1)
        self.assertIn("try 2", run(f))
        self.assertEqual(f.modes[-1], ("DP-1", "2"))
        f = Fake(line(46.8), bad=99)
        self.assertIn("left at 120 Hz", run(f))
        self.assertEqual(f.modes, [("DP-1", "4"), ("DP-1", "2")] * 3 + [("DP-1", "4")])
        self.assertEqual(len(f.told), 1)

    def test_a_rate_with_slower_speeds_left_has_a_picture(self):
        """At 60 Hz the driver goes on to the next speed after one failure"""
        f = Fake(line(46.8), [screen(current="1")])
        run(f)
        self.assertEqual(f.modes, [])

    def test_all_speeds_failed(self):
        mode = screen()["modes"][0]
        every = [(4, 540000), (4, 270000), (4, 162000), (2, 540000), (2, 270000), (1, 540000)]
        self.assertTrue(lc.dark(every, mode))
        self.assertFalse(lc.dark(every[:-1], mode))

    def test_only_the_last_attempt_counts(self):
        self.assertEqual(lc.failures(line(46.8) + line(50.0, bw=270000) + line(50.3, bw=162000), 46), [(4, 270000), (4, 162000)])

    def test_other_connectors_and_screens_that_are_off(self):
        f = Fake(line(46.8), [screen("HDMI-A-1"), screen("DP-2", enabled=False), screen("DP-3", connected=False)])
        run(f)
        self.assertEqual(f.modes, [])

    def test_look_changes_nothing(self):
        f = Fake(line(46.8))
        self.assertIn("no picture on DP-1", run(f, "--look"))
        self.assertEqual(f.modes, [])

    def test_the_mode_is_looked_up_again(self):
        """Its number has changed since, because another screen came or went"""
        moved = screen()
        for m in moved["modes"]:
            m["id"] = str(int(m["id"]) + 30)
        s, ran = lc.System(), []
        s.state = lambda: {"outputs": [moved]}
        s.run = lambda *cmd: ran.append(cmd) or ""
        settle, lc.SETTLE = lc.SETTLE, 0
        try:
            s.set_mode(screen(), screen()["modes"][3])
            s.state = lambda: {"outputs": []}   # unplugged meanwhile
            s.set_mode(screen(), screen()["modes"][3])
        finally:
            lc.SETTLE = settle
        self.assertEqual(ran, [("kscreen-doctor", "output.DP-1.mode.34")])

    def test_no_kwin_service(self):
        f = Fake(line(46.8), started=None)
        run(f)
        self.assertEqual(f.modes, [])


if __name__ == "__main__":
    unittest.main()
