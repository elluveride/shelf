"""shelf-not-responding and its kwin_killer_helper wrapper, offscreen: the alert loads without QML errors, goes away
when the app ends or KWin says so, and everything it can't handle reaches KDE's helper with KWin's arguments intact.
Usage: test_not_responding.py <shelf-not-responding> <kwin_killer_helper>"""
import os
import signal
import subprocess
import sys
import tempfile
import time
import unittest

ALERT, WRAPPER = sys.argv.pop(1), sys.argv.pop(1)


class NotResponding(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.kde = os.path.join(self.tmp.name, "kde-helper")
        self.called = os.path.join(self.tmp.name, "called")
        with open(self.kde, "w") as f:
            f.write(f'#!/bin/sh\nprintf "%s\\n" "$@" > {self.called}\n')
        os.chmod(self.kde, 0o755)
        self.hung = subprocess.Popen(["sleep", "60"])
        self.addCleanup(lambda: (self.hung.kill(), self.hung.wait()))

    def args(self, pid=None, host="localhost"):
        return ["-platform", "offscreen", "--pid", str(pid or self.hung.pid), "--windowname", "Untitled",
                "--applicationname", "org.example.Editor", "--wid", "", "--hostname", host, "--timestamp", ""]

    def start(self, args, session="1", **env):
        e = dict(os.environ, SHELF_SESSION=session, SHELF_NOT_RESPONDING=ALERT, SHELF_KDE_KILLER=self.kde,
                 QT_QUICK_BACKEND="software", QT_FORCE_STDERR_LOGGING="1", XDG_CONFIG_HOME=self.tmp.name, **env)
        p = subprocess.Popen([WRAPPER, *args], env=e, stderr=subprocess.PIPE, text=True)
        self.addCleanup(lambda: (p.poll() is None and p.kill(), p.wait(), p.stderr.close()))
        return p

    def kde_args(self):
        with open(self.called) as f:
            return f.read().split("\n")[:-1]

    def test_alert_loads_and_leaves_with_the_app(self):
        p = self.start(self.args())
        time.sleep(2)
        self.assertIsNone(p.poll(), "the alert should be up")
        self.assertFalse(os.path.exists(self.called))
        self.hung.kill()
        self.hung.wait()
        self.assertEqual(p.wait(5), 0)
        err = p.stderr.read()
        for bad in ("TypeError", "ReferenceError", "Unable to assign", "is not a type", ".qml:"):
            self.assertNotIn(bad, err)

    def test_kwin_takes_it_back_when_the_app_answers(self):
        p = self.start(self.args())
        time.sleep(1.5)
        p.send_signal(signal.SIGTERM)   # KillPrompt::quit(): the wrapper has to have exec'ed the alert
        self.assertEqual(p.wait(5), -signal.SIGTERM)
        self.assertIsNone(self.hung.poll(), "the app is left alone")

    def test_other_sessions_get_kdes_dialog(self):
        self.start(self.args(), session="").wait(5)
        self.assertEqual(self.kde_args(), self.args())

    def test_what_it_cant_handle_goes_to_kdes_helper(self):
        for args in (self.args(host="elsewhere"), self.args(pid=1), self.args(pid=2 ** 22 - 1)):
            with self.subTest(args=args):
                self.start(args).wait(10)
                self.assertEqual(self.kde_args(), args)
                os.unlink(self.called)

    def test_a_missing_alert_falls_back(self):
        e = dict(os.environ, SHELF_SESSION="1", SHELF_NOT_RESPONDING="/nonexistent", SHELF_KDE_KILLER=self.kde)
        subprocess.run([WRAPPER, *self.args()], env=e, check=True, timeout=5)
        self.assertEqual(self.kde_args(), self.args())


if __name__ == "__main__":
    unittest.main()
