"""Runs e2e_dbus.py on a private bus (dbus-run-session). Skips when dbus-next or dbus-run-session is missing, unless
SHELF_AGENT_REQUIRE_DBUS=1 (CTest sets it), where a missing dependency is a failure."""
import os
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


def _missing():
    try:
        import dbus_next  # noqa: F401
    except ImportError:
        return "python-dbus-next is not installed"
    if not shutil.which("dbus-run-session"):
        return "dbus-run-session is not installed"
    return None


class DBusEndToEnd(unittest.TestCase):
    def test_daemon_over_dbus(self):
        why = _missing()
        if why:
            if os.environ.get("SHELF_AGENT_REQUIRE_DBUS") == "1":
                self.fail(why)
            self.skipTest(why)
        for extra in ([], ["--claude"]):   # API key mode (mock Messages API), Claude account mode (fake claude)
            with self.subTest(mode=extra or "api"):
                r = subprocess.run(["dbus-run-session", f"--config-file={HERE.parents[1] / 'tools/dev/bare-bus.conf'}", "--", sys.executable, str(HERE / "e2e_dbus.py"), *extra],
                                   capture_output=True, text=True, timeout=120)
                sys.stdout.write(r.stdout)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


if __name__ == "__main__":
    unittest.main()
