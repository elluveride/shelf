"""A crash of one of our own programs fails a nested run (tools/dev/crashes.py, test-bus.sh), and leaves no core file."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

DEV = Path(__file__).resolve().parents[1] / "dev"
sys.path.insert(0, str(DEV))
import crashes  # noqa: E402


def entry(exe, tag, as_bytes=False):
    env = f"A=1\nSHELF_CRASH_TAG={tag}\nB=2"
    return json.dumps({"COREDUMP_EXE": exe, "COREDUMP_SIGNAL_NAME": "SIGSEGV", "COREDUMP_PID": "7", "COREDUMP_ENVIRON": list(env.encode()) if as_bytes else env})


def journal_keeps_crashes():
    if not (shutil.which("journalctl") and shutil.which("dbus-run-session") and os.path.isdir("/run/systemd/system")):
        return False
    return "systemd-coredump" in Path("/proc/sys/kernel/core_pattern").read_text()


class Crashes(unittest.TestCase):
    def test_whose(self):
        lines = [entry("/x/prefix/bin/shelf-finder", "t1"), entry("/usr/lib/xdg-desktop-portal-kde", "t1"), entry("/usr/lib/xdg-desktop-portal-shelf", "t1", True),
                 entry("/x/bin/shelf-shell", "t10"), entry("/x/bin/shelf-shell (deleted)", "t1")]
        self.assertEqual([c[0] for c in crashes.parse(lines, "t1")], ["shelf-finder", "xdg-desktop-portal-shelf", "shelf-shell"])

    @unittest.skipUnless(journal_keeps_crashes(), "nobody writes crashes down here")
    def test_a_run_with_a_crash_fails(self):
        with tempfile.TemporaryDirectory() as d:
            for name in ("shelf-crashprobe", "foreign-crashprobe"):
                shutil.copy(shutil.which("sleep"), f"{d}/{name}")
            run = 'ulimit -c; "$0" 60 & p=$!; sleep 0.3; kill -SEGV $p; wait $p; exit 0'
            env = {k: v for k, v in os.environ.items() if k not in ("SHELF_CORES", "SHELF_CRASH_OK")}
            since = time.time()
            bad = subprocess.run([DEV / "test-bus.sh", "bash", "-c", run, f"{d}/shelf-crashprobe"], env=env, capture_output=True, text=True)
            self.assertEqual(bad.returncode, 99, bad.stdout + bad.stderr)
            self.assertIn("shelf-crashprobe crashed (SIGSEGV", bad.stdout)
            self.assertEqual(bad.stdout.split()[0], "0")      # no core file
            fine = subprocess.run([DEV / "test-bus.sh", "bash", "-c", run, f"{d}/foreign-crashprobe"], env=env, capture_output=True, text=True)
            self.assertEqual(fine.returncode, 0, fine.stdout)
            self.assertLess(time.time() - since, 60)

    def test_exit_code_and_arguments_go_through(self):
        r = subprocess.run([DEV / "test-bus.sh", "bash", "-c", 'cat; echo "$1"; exit 3', "x", "two words"], input="in ", capture_output=True, text=True)
        self.assertEqual((r.returncode, r.stdout), (3, "in two words\n"))


if __name__ == "__main__":
    unittest.main()
