#!/usr/bin/env python3
"""Setup Assistant session wiring and privileged helper.

    python3 test_setup_assistant.py KeydHelper   # shelf-keyd-layout accepts exactly pc|mac|off (+ --dry-run)
    python3 test_setup_assistant.py Autostart    # launches only in a Shelf session with .pending and no .done

Autostart needs SETUP_ASSISTANT_BIN (the built shelf-setup-assistant). Stdlib only.
"""
import os
import subprocess
import sys
import tempfile
import time
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
APP = HERE.parent
HELPER = APP / "helper" / "shelf-keyd-layout"
POLICY = APP / "helper" / "org.shelf.keyd-layout.policy"
AUTOSTART = APP / "org.shelf.setupassistant.autostart.desktop"


def run(*args, env=None, timeout=20):
    return subprocess.run(list(args), capture_output=True, text=True, env=env, timeout=timeout)


class KeydHelper(unittest.TestCase):
    def helper(self, *args):
        return run("sh", str(HELPER), *args)

    def test_rejects_anything_but_pc_mac_off(self):
        bad = [[], [""], ["PC"], ["Mac"], ["pc "], [" pc"], ["pc;id"], ["pc && id"], ["$(id)"], ["../base"],
               ["/etc/passwd"], ["custom"], ["--help"], ["pc", "mac"], ["pc", "--force"], ["--dry-run", "pc"],
               ["pc\n"], ["mac", "--dry-run", "x"], ["off", "--dry-run=1"]]
        for args in bad:
            with self.subTest(args=args):
                r = self.helper(*args)
                self.assertEqual(r.returncode, 2, r)
                self.assertEqual(r.stdout, "")          # nothing was run, not even in dry-run form
                self.assertIn("usage", r.stderr)

    def test_dry_run_actions(self):
        r = self.helper("pc", "--dry-run")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("install -Dm644 /usr/share/shelf/keyd/base.conf /etc/keyd/shelf.conf", r.stdout)
        self.assertIn("systemctl enable --now keyd.service", r.stdout)
        r = self.helper("mac", "--dry-run")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("/usr/share/shelf/keyd/mac-layout.conf /etc/keyd/shelf.conf", r.stdout)
        r = self.helper("off", "--dry-run")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("rm -f /etc/keyd/shelf.conf", r.stdout)
        self.assertNotIn("install", r.stdout)

    def test_ignores_environment(self):
        # pkexec scrubs the environment, but the helper must not depend on that: no path comes from the caller
        env = dict(os.environ, SHARE="/tmp/evil", CONF="/tmp/evil.conf", SHELF_KEYD_CONF="/tmp/evil.conf",
                   PATH="/tmp/evil:" + os.environ.get("PATH", ""))
        r = run("sh", str(HELPER), "pc", "--dry-run", env=env)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertNotIn("evil", r.stdout)

    def test_polkit_policy(self):
        root = ET.parse(POLICY).getroot()
        actions = root.findall("action")
        self.assertEqual(len(actions), 1)
        a = actions[0]
        self.assertEqual(a.get("id"), "org.shelf.keyd-layout")
        ann = {x.get("key"): x.text for x in a.findall("annotate")}
        self.assertEqual(ann.get("org.freedesktop.policykit.exec.path"), "/usr/lib/shelf/shelf-keyd-layout")
        d = a.find("defaults")
        assert d is not None
        self.assertEqual(d.findtext("allow_active"), "auth_admin_keep")   # an admin password, never 'yes'
        self.assertEqual(d.findtext("allow_any"), "no")


class Autostart(unittest.TestCase):
    def setUp(self):
        self.bin = os.environ.get("SETUP_ASSISTANT_BIN")
        if not self.bin:
            self.skipTest("SETUP_ASSISTANT_BIN not set")
        self.td = tempfile.TemporaryDirectory()
        self.data = Path(self.td.name) / "data"
        (self.data / "shelf").mkdir(parents=True)
        self.env = dict(os.environ, XDG_DATA_HOME=str(self.data), XDG_CONFIG_HOME=str(Path(self.td.name) / "config"),
                        HOME=self.td.name, QT_QPA_PLATFORM="offscreen", SHELF_SESSION="1")

    def tearDown(self):
        self.td.cleanup()

    def check(self, env=None):
        return run(self.bin, "--autostart-check", env=env or self.env).returncode

    def touch(self, name):
        (self.data / "shelf" / name).write_text("")

    def test_condition(self):
        self.assertEqual(self.check(), 1)                         # fresh account without the installer: no
        self.touch("setup-assistant.pending")
        self.assertEqual(self.check(), 0)                         # installer left .pending: launch
        plasma = dict(self.env)
        plasma.pop("SHELF_SESSION")
        self.assertEqual(self.check(plasma), 1)                   # a plain Plasma login never shows it
        self.touch("setup-assistant.done")
        self.assertEqual(self.check(), 1)                         # finished once: never again

    def test_autostart_exits_at_once_when_done(self):
        self.touch("setup-assistant.pending")
        self.touch("setup-assistant.done")
        t = time.monotonic()
        r = run(self.bin, "--autostart", env=self.env, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertLess(time.monotonic() - t, 15)
        self.assertTrue((self.data / "shelf" / "setup-assistant.pending").exists())   # nothing touched

    def test_autostart_entry(self):
        text = AUTOSTART.read_text()
        lines = dict(l.split("=", 1) for l in text.splitlines() if "=" in l and not l.startswith("#"))
        self.assertEqual(lines["Exec"], "shelf-setup-assistant --autostart")
        self.assertEqual(lines["Type"], "Application")
        self.assertEqual(lines.get("NoDisplay"), "true")
        self.assertIn("KDE", lines.get("OnlyShowIn", ""))


if __name__ == "__main__":
    unittest.main(argv=sys.argv, verbosity=2)
