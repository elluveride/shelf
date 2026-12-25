"""The shell may keep 4096 files open. What it starts must not inherit that (shell/backend/launch.h)."""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class LaunchLimits(unittest.TestCase):
    def test_every_program_goes_through_launch_h(self):
        for f in (ROOT / "shell").rglob("*.cpp"):
            if "tests" in f.parts:
                continue
            text = f.read_text()
            self.assertNotIn("QProcess::startDetached(", text, f"{f.name}: use Launch::detached")
            self.assertLessEqual(len(re.findall(r"\.startDetached\(", text)), text.count("setChildProcessModifier(Launch::usualLimits)"), f.name)


if __name__ == "__main__":
    unittest.main()
