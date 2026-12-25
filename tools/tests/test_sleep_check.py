"""shelf-sleep-check: what it makes of a sleep's journal. The first case is the log of 8 December, shortened."""
import importlib.machinery
import importlib.util
import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
loader = importlib.machinery.SourceFileLoader("shelf_sleep_check", str(ROOT / "tools/shelf-sleep-check"))
chk = importlib.util.module_from_spec(importlib.util.spec_from_loader("shelf_sleep_check", loader))
sys.dont_write_bytecode, _was = True, sys.dont_write_bytecode
loader.exec_module(chk)
sys.dont_write_bytecode = _was
T0 = 1796791457.0
REFUSED = [(705.2, "PM: suspend entry (deep)"), (713.1, "Freezing user space processes completed (elapsed 7.807 seconds)"),
           (719.2, "ACPI: PM: Preparing to enter system sleep state S3"), (720.0, "Wakeup pending. Abort CPU freeze"),
           (720.0, "ACPI: PM: Waking up from system sleep state S3"), (721.4, "PM: suspend exit")]
SLEPT = [(705.2, "PM: suspend entry (deep)"), (709.0, "ACPI: PM: Preparing to enter system sleep state S3"),
         (709.5, "ACPI: PM: Low-level resume complete"), (709.6, "ACPI: PM: Waking up from system sleep state S3"), (711.0, "PM: suspend exit")]


def kernel(lines):
    return [{"mono": m, "t": T0 + m - 705, "text": s, "id": "", "exe": "", "boot": "b", "kernel": True} for m, s in lines]


def start():
    return {"mono": 705.0, "t": T0, "text": "Performing sleep operation 'suspend'...", "id": chk.START, "boot": "b", "exe": ""}


def stop(mono, asleep, text="System returned from sleep operation 'suspend'."):
    return {"mono": mono, "t": T0 + mono - 705 + asleep, "text": text, "id": chk.STOP, "boot": "b", "exe": ""}


class SleepCheck(unittest.TestCase):
    def judge(self, lines, end=None, dumps=(), boot="other"):
        return chk.judge(start(), end, kernel(lines), list(dumps), boot)

    def test_refused_then_lost_in_the_second_try(self):
        r = self.judge([*REFUSED, (721.4, "PM: suspend entry (s2idle)")])
        self.assertEqual((r["how"], r["tries"], r["fallback"]), ("lost", ["deep", "s2idle"], True))
        self.assertIn("wake up", r["why"])
        self.assertIn("last thing in the journal", chk.words(r))

    def test_refused_and_stayed_on(self):
        r = self.judge(REFUSED, stop(721.5, 0, "Failed to put system to sleep. System resumed again: Device or resource busy"))
        self.assertEqual((r["how"], r["fallback"], r["asleep"]), ("refused", False, 0))

    def test_slept(self):
        r = self.judge(SLEPT, stop(711.1, 60))
        self.assertEqual((r["how"], r["asleep"], r["why"], r["after"]), ("woke", 60, "", []))

    def test_slept_but_never_came_back(self):
        r = self.judge(SLEPT[:2])
        self.assertEqual((r["how"], r["fallback"]), ("lost", False))
        self.assertEqual(self.judge(SLEPT[:2], boot="b")["how"], "going")

    def test_second_try_worked(self):
        r = self.judge([*REFUSED, (721.4, "PM: suspend entry (s2idle)"), (723.0, "PM: suspend exit")], stop(723.1, 30))
        self.assertEqual((r["how"], r["fallback"], r["asleep"]), ("woke", True, 30))

    def test_trouble_after_waking(self):
        bad = "nouveau 0000:01:00.0: gsp: mmu fault queued"
        dump = {"mono": 715.0, "t": T0, "text": "", "id": chk.DUMP, "boot": "b", "exe": "/usr/bin/kwin_wayland"}
        r = self.judge([*SLEPT, (712.0, bad)], stop(711.1, 60), [dump])
        self.assertEqual(r["after"], ["the graphics driver reported errors", "crashed: kwin_wayland"])
        self.assertEqual(self.judge([*SLEPT, (900.0, bad)], stop(711.1, 60), [{**dump, "mono": 900.0}])["after"], [])

    def test_a_program_that_would_not_freeze(self):
        r = self.judge([(705.2, "PM: suspend entry (deep)"), (725.3, "Freezing user space processes failed after 20.001 seconds (1 tasks refusing to freeze, wq_busy=0):"),
                        (725.4, "PM: suspend exit")], stop(725.5, 0, "Failed to put system to sleep. System resumed again: Device or resource busy"))
        self.assertEqual((r["how"], r["why"]), ("refused", "a program didn't stop in time"))

    def test_hibernation(self):   # the kernel says nothing about a "suspend entry" then; the boot goes on when it comes back
        log = [(705.2, "PM: hibernation: hibernation entry"), (712.0, "PM: hibernation: hibernation exit")]
        r = self.judge(log, stop(712.1, 3600, "System returned from sleep operation 'hibernate'."), boot="b")
        self.assertEqual((r["how"], r["asleep"], r["fallback"]), ("woke", 3600, False))
        r = self.judge(log, stop(712.1, 0, "Failed to put system to sleep. System resumed again: No space left on device"))
        self.assertEqual(r["how"], "refused")
        r = self.judge(log[:1])   # the picture on the disk was thrown away: what was open is gone
        self.assertEqual(r["how"], "lost")
        self.assertTrue(chk.words(r))

    def test_which_states_systemd_tries(self):
        self.assertEqual(chk.states("[Sleep]\n#SuspendState=mem standby freeze\n", "262.2"), ["mem", "standby", "freeze"])
        self.assertEqual(chk.states("", "262.3"), ["mem"])
        self.assertEqual(chk.states("", "263"), ["mem"])
        own = (ROOT / "session/sleep/50-shelf-sleep.conf").read_text()
        self.assertEqual(chk.states("[Sleep]\n#SuspendState=x\n" + own, "262.2"), ["mem"])
        self.assertEqual(chk.states("SuspendState=mem\nSuspendState=\n", "262.2"), ["mem", "standby", "freeze"])   # an empty one resets

    def test_it_changes_nothing(self):
        text = (ROOT / "tools/shelf-sleep-check").read_text()
        for word in ("write_text", "\"w\"", "systemctl\", \"suspend", "Suspend(", "os.remove"):
            self.assertNotIn(word, text)
        for f in ("50-shelf-sleep.conf", "90-shelf-wakeup.rules"):   # packaged where nothing reads them
            self.assertIn(f"sleep/{f}", (ROOT / "session/CMakeLists.txt").read_text())
        self.assertNotIn("sleep.conf.d", (ROOT / "packaging/arch/shelf/PKGBUILD").read_text())


if __name__ == "__main__":
    unittest.main()
