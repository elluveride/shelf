"""session/shelf-kwin-rescue: which lines count, and when KWin is ended"""
import importlib.machinery
import importlib.util
import unittest
from pathlib import Path

PATH = Path(__file__).resolve().parents[2] / "session/shelf-kwin-rescue"
loader = importlib.machinery.SourceFileLoader("kwin_rescue", str(PATH))
R = importlib.util.module_from_spec(importlib.util.spec_from_loader("kwin_rescue", loader))
loader.exec_module(R)

# as recorded on 30 and 31 December 2026
KERNEL = {"_TRANSPORT": "kernel", "SYSLOG_IDENTIFIER": "kernel", "MESSAGE": "nouveau 0000:01:00.0: kwin_wayland[1623]: channel 10 killed!"}
MESA = {"_TRANSPORT": "stdout", "_UID": "1000", "_COMM": "kwin_wayland", "_PID": "1623", "SYSLOG_IDENTIFIER": "kwin_wayland_wrapper",
        "MESSAGE": "MESA: error: ZINK: vkQueueSubmit failed (VK_ERROR_DEVICE_LOST)"}


class Lines(unittest.TestCase):
    def blamed(self, entry, **change):
        return R.blamed({**entry, **change}, 1000)

    def test_recorded(self):
        self.assertEqual(self.blamed(KERNEL), 1623)
        self.assertEqual(self.blamed(MESA), 1623)
        self.assertEqual(self.blamed(MESA, MESSAGE="MESA: error: zink: DEVICE LOST!"), 1623)

    def test_lies(self):
        for entry, change in (
                (KERNEL, {"_TRANSPORT": "syslog"}), (KERNEL, {"_TRANSPORT": "stdout", "_COMM": "python3", "_UID": "1000", "_PID": "5"}),
                (KERNEL, {"MESSAGE": "nouveau 0000:01:00.0: zen[1623]: channel 10 killed!"}),
                (KERNEL, {"MESSAGE": "nouveau 0000:01:00.0: x kwin_wayland[1623]: channel 10 killed!"}),
                (KERNEL, {"MESSAGE": "nouveau 0000:01:00.0: kwin_wayland[16[999]: channel 10 killed!"}),
                (KERNEL, {"MESSAGE": "nouveau 0000:01:00.0: gsp: mmu fault queued"}),
                (MESA, {"_COMM": "zen"}), (MESA, {"_COMM": "Xwayland"}), (MESA, {"_UID": "1001"}), (MESA, {"_TRANSPORT": "journal"}),
                (MESA, {"_TRANSPORT": "syslog"}), (MESA, {"MESSAGE": "title: MESA: error: zink: DEVICE LOST!"}),
                (MESA, {"MESSAGE": [77, 69]}), (MESA, {"MESSAGE": None}), (MESA, {"MESSAGE": "MESA: error: something else"})):
            self.assertIsNone(self.blamed(entry, **change), change)


class Fake:
    def __init__(self, silent=(True, True), kwin=1623, locked_ok=True, ended=()):
        self.answers, self.pid, self.locked_ok, self.times = list(silent), kwin, locked_ok, list(ended)
        self.clock, self.killed, self.told = 10000.0, [], []

    def now(self): return self.clock
    def sleep(self, s): self.clock += s
    def kwin(self): return self.pid
    def silent(self, pid): return self.answers.pop(0)
    def keep_locked(self, pid): return self.locked_ok
    def ended(self): return self.times
    def remember(self, times): self.times = times
    def shell_ready(self): return True
    def tell(self, *text): self.told.append(text)

    def end(self, pid):
        self.killed.append(pid)
        self.pid = 2000
        return True


class Decisions(unittest.TestCase):
    def look(self, fake, pid=1623):
        return R.look(fake, pid, lambda text: None)

    def test_hangs(self):
        f = Fake()
        self.assertEqual(self.look(f), "restarted")
        self.assertEqual((f.killed, len(f.told), len(f.times)), ([1623], 1, 1))

    def test_left_alone(self):
        for f, word in ((Fake(silent=(False,)), "answers"), (Fake(silent=(True, False)), "answers"), (Fake(kwin=7), "other"), (Fake(kwin=None), "other"),
                        (Fake(locked_ok=False), "locked"), (Fake(ended=(9500, 9600, 9700)), "too often")):
            self.assertEqual(self.look(f), word)
            self.assertEqual((f.killed, f.told), ([], []), word)

    def test_old_ones_dont_count(self):
        f = Fake(ended=(9000, 9600, 9700))
        self.assertEqual(self.look(f), "restarted")
        self.assertEqual(len(f.times), 3)


if __name__ == "__main__":
    unittest.main()
