"""apps/settings/qml/SearchIndex.js (System Settings' search) holds every label the panes show today."""
import pathlib
import subprocess
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class SettingsIndex(unittest.TestCase):
    def test_up_to_date(self):
        p = subprocess.run([sys.executable, str(ROOT / "tools/gen-settings-index.py"), "--check"], capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)


if __name__ == "__main__":
    unittest.main()
