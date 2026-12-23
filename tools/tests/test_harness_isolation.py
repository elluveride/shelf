"""The nested harness and the tests stay away from the developer's Trash, files and signed-in claude CLI."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEV = REPO / "tools" / "dev"


class HarnessIsolationTest(unittest.TestCase):
    def test_every_harness_script_moves_home(self):
        nested = [f for f in DEV.glob("*.sh") if "kwin_wayland --virtual" in f.read_text(encoding="utf-8")]
        self.assertGreater(len(nested), 3)
        for f in nested:
            with self.subTest(f.name):
                text = f.read_text(encoding="utf-8")
                self.assertIn("own-home.sh", text)
                self.assertLess(text.index("own-home.sh"), text.index("kwin_wayland --virtual"))

    def test_own_home(self):
        with tempfile.TemporaryDirectory() as d:
            env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "SHELF_"))} | {"HOME": d + "/real", "OUT": d + "/out"}
            out = subprocess.run(["bash", "-uc", f'. "{DEV}/own-home.sh"; echo "$HOME $XDG_DATA_HOME $XDG_STATE_HOME $XDG_CACHE_HOME"; '
                                  'echo "$SHELF_AGENT_CLAUDE"'], env=env, capture_output=True, text=True, check=True).stdout.split()
            self.assertTrue(all(p.startswith(d + "/out/") for p in out[:4]), out)
            self.assertEqual(out[4], "/nonexistent/claude")

    def test_tests_never_find_the_real_claude(self):
        for f in ("apps/settings/tests/settings-smoke.sh", "apps/jarvis/tests/app-flow.sh", "apps/jarvis/tests/smoke.sh",
                  "agent/tests/e2e_dbus.py"):
            self.assertRegex((REPO / f).read_text(encoding="utf-8"), r"SHELF_AGENT_CLAUDE=\"?/nonexistent/claude", f)


if __name__ == "__main__":
    unittest.main()
