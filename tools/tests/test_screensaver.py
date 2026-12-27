"""The screen saver runs inside the lock screen and can't import ShelfKit: its numbers repeat design/tokens.json, its clock
repeats LoginScreen.qml, and it may not grow a way to unlock. Run: python3 -m unittest discover tools/tests"""
import json
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent.parent
SAVER = REPO / "themes/lockscreen/org.shelf.lockscreen/contents/lockscreen/saver"


def code(path):
    return re.sub(r"//[^\n]*", "", path.read_text(encoding="utf-8"))


class ScreenSaver(unittest.TestCase):
    def setUp(self):
        self.tokens = json.loads((REPO / "design/tokens.json").read_text())
        self.picture, self.lock = code(SAVER / "SaverPicture.qml"), code(SAVER / "LockSaver.qml")

    def number(self, src, name):
        return float(re.search(rf"property (?:int|real) {name}: ([\d.]+)", src).group(1))

    def test_tokens(self):
        for name in ("stepMs", "zoom", "zoomSeconds", "driftSeconds"):
            self.assertEqual(self.number(self.picture, name), self.tokens["metrics"]["screenSaver"][name], name)
        m = self.tokens["motion"]
        for name in ("saverInMs", "saverOutMs"):
            self.assertEqual(self.number(self.lock, name), m[name], name)
        curve = json.loads(re.search(r"bezierCurve: (\[[^\]]*\])", self.lock).group(1))
        self.assertEqual(curve, m["curves"]["easeInOut"] + [1, 1])

    def test_at_most_30_redraws_a_second(self):
        self.assertGreaterEqual(self.number(self.picture, "stepMs"), 1000 / 30)

    def test_fade_is_over_before_the_shortest_usual_grace_time(self):
        m = self.tokens["motion"]
        self.assertLess(m["saverHoldMs"] + m["saverInMs"], 5000)
        lock = code(SAVER.parent / "LockScreen.qml")
        gone = int(re.search(r"id: saverGone; interval: (\d+)", lock).group(1))
        self.assertGreater(gone, m["saverOutMs"])
        self.assertLessEqual(gone, 1000)

    def test_clock_is_the_lock_screens(self):
        login = code(REPO / "themes/login/LoginScreen.qml")
        for part in ("root.height * 0.1205 - baselineOffset", "root.height * 0.0275", "root.height * 0.1455",
                     "root.height * 0.2406 - face.baselineOffset", "Qt.rgba(1, 1, 1, 0.62)", "Qt.rgba(1, 1, 1, 0.40)", '"ddd MMM d"'):
            self.assertIn(part, login)
            self.assertIn(part, self.picture)

    def test_it_cannot_unlock(self):
        for f in SAVER.glob("*"):
            for word in ("authenticator", "Qt.quit", "Qt.exit", "respond", "XMLHttpRequest", "org.kde", "QtMultimedia"):
                self.assertNotIn(word, code(f), f"{f.name}: {word}")

    def test_the_fade_needs_the_grace_time(self):   # the desktop's picture is never drawn once a password is due
        cpp = code(REPO / "kwin/effects/glass/saverfade.cpp")
        self.assertRegex(cpp, r"void SaverFade::capture\(\)\s*\{\s*if \(active\(\) \|\| !inGrace\(\)")
        self.assertRegex(cpp, r"void SaverFade::draw\([^)]*\)\s*\{[^}]*?if \([^\n]*!inGrace\(\)\)\s*return;")


if __name__ == "__main__":
    unittest.main()
