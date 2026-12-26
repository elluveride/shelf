"""No test session starts installed D-Bus services on its own: KDE's portal and ksecretd aborted without a display and left over a
hundred crash dumps on the developer's PC, and Jarvis' real daemon could be reached. (tools/dev/test-bus.sh, bare-bus.conf)"""
import os
import re
import shutil
import subprocess
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
NAMES = ["busctl", "--user", "call", "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListActivatableNames"]
STARTS = re.compile(r"""dbus-run-session["']?,?\s+["'$f-]|\$\{DBUS_RUN_SESSION(?:_EXECUTABLE)?\}\s""")


class PrivateBuses(unittest.TestCase):
    def test_every_session_names_its_configuration(self):
        seen = 0
        for ext in ("sh", "py", "txt", "cpp"):
            for path in REPO.rglob(f"*.{ext}"):
                name = str(path.relative_to(REPO))
                if name.startswith(("build", ".")) or name in ("tools/dev/test-bus.sh", "tools/tests/test_private_buses.py"):
                    continue
                for line in path.read_text(encoding="utf-8", errors="replace").split("\n"):
                    if STARTS.search(line) and not line.lstrip().startswith(("#", "//", "Run")):
                        seen += 1
                        self.assertIn("config-file", line, name)
        self.assertGreater(seen, 8)

    @unittest.skipUnless(shutil.which("dbus-run-session") and shutil.which("busctl"), "needs dbus-run-session and busctl")
    def test_the_harness_bus_cannot_start_kdes_portal_or_wallet(self):
        env = {k: v for k, v in os.environ.items() if k != "SHELF_TEST_BUS"}
        out = subprocess.run([REPO / "tools/dev/test-bus.sh", *NAMES], cwd="/", env=env, capture_output=True, text=True, timeout=30).stdout
        self.assertIn("org.a11y.Bus", out)
        self.assertIn("org.kde.kpasswdserver6", out)
        for name in ("portal.desktop", "portal.Desktop", "wallet", "secret", "org.shelf"):
            self.assertNotIn(name, out)


if __name__ == "__main__":
    unittest.main()
