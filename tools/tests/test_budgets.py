"""The arithmetic of tools/dev/budgets.py: late frames, what belongs to a Shelf session, login times out of a journal."""
import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("budgets", Path(__file__).resolve().parents[2] / "tools/dev/budgets.py")
b = importlib.util.module_from_spec(spec)
spec.loader.exec_module(b)


class Budgets(unittest.TestCase):
    def test_frames(self):
        def of(iv, **k):
            return b.frames({"outputs": [{"name": "a", "refreshHz": 200.0, "frames": len(iv), "intervalsMs": iv}, {"name": "b", "refreshHz": 60, "frames": 0, "intervalsMs": []}]}, **k)
        self.assertEqual(of([5.0] * 100)["dropped"], 0)
        self.assertAlmostEqual(of([5.0] * 98 + [10.0, 20.0])["dropped"], 4)   # one and three refreshes without a new picture
        self.assertEqual(of([5.0] * 99 + [450.0])["dropped"], 0)   # a pause: nothing changed on the screen
        self.assertEqual(of([15.0] + [5.0] * 99, first=1)["dropped"], 0)
        self.assertEqual(of([5.0] * 20), {})   # too few to say anything

    def test_what_belongs_to_the_session(self):
        u = "0::/user.slice/user-1000.slice/user@1000.service/"
        for path in ("session.slice/shelf-shell.service", "session.slice/plasma-kwin_wayland.service", "background.slice/shelf-polkit-agent.service", "app.slice/shelf-agent.service", "app.slice/dconf.service"):
            self.assertTrue(b.belongs(u + path), path)
        for path in ("app.slice/app-shelf-hermes_desktop-1600-1.scope", "app.slice/m6-build.service"):
            self.assertFalse(b.belongs(u + path), path)
        self.assertTrue(b.belongs("0::/user.slice/user-1000.slice/session-3.scope"))

    def test_logins(self):
        def e(t, msg, **k):
            return {"__REALTIME_TIMESTAMP": str(int(t * 1e6)), "MESSAGE": msg, **k}
        sddm, splash = {"SYSLOG_IDENTIFIER": "sddm"}, {"USER_UNIT": "plasma-ksplash.service"}
        log = [e(100, "Message received from greeter: Login", **sddm), e(101, "Starting Splash screen shown during boot...", **splash), e(103.25, "Finished Splash screen shown during boot.", **splash),
               e(103.3, "plasma-ksplash.service: Consumed 1s", **splash), e(200, "Message received from greeter: Login", **sddm), e(232, "Finished Splash screen shown during boot.", **splash)]
        self.assertEqual([s for _, s in b.logins(log)], [3.25])   # the second one ran into the splash's 30 s limit

    def test_login_phases(self):
        """the shell's own line ends a login; a skipped splash doesn't, and a shell started again later is no login"""
        def e(t, who, msg, **k):
            return {"__REALTIME_TIMESTAMP": str(int(t * 1e6)), "MESSAGE": msg, "SYSLOG_IDENTIFIER": who, **k}
        line = "login: desktop after 2200 ms (shell started 300, KWin answered 1300, surfaces built 1500, first frame 1900, all drawn 2000)"
        log = [e(100, "sddm", "Message received from greeter: Login"), e(100.09, "sddm-helper", 'Starting Wayland user session: "x" "startshelf"'), e(100.3, "systemd", "Starting KDE Wayland Compositor..."),
               e(100.4, "systemd", "Started Shelf shell (menu bar)."), e(100.5, "systemd", "Splash screen shown during boot skipped, unmet condition check", USER_UNIT="plasma-ksplash.service"),
               e(100.9, "kwin_wayland", "drmSetClientCap for Atomic Mode Setting failed. Using legacy mode on GPU"), e(102.4, "shelf-shell", line), e(900, "shelf-shell", line)]
        p, = b.login_phases(log)
        self.assertEqual(p["total"], 2.4)
        self.assertEqual(p["phases"], {"session": 90, "startshelf": 200, "KWin": 300, "shell started": 500, "outputs": 900, "KWin answered": 1500, "surfaces built": 1700, "first frame": 2100,
                                       "all drawn": 2200, "desktop": 2400})
        self.assertEqual(b.login_text([p]).split(": ", 1)[1].split(", ")[:2], ["session 90", "startshelf 200"])


if __name__ == "__main__":
    unittest.main()
