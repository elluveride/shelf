"""shelf-record: which sessions, days and crashes it finds in a journal, and that the kept record outlives the journal."""
import datetime as dt
import importlib.machinery
import importlib.util
import json
import os
import pathlib
import subprocess
import tempfile
import time
import unittest

TOOL = pathlib.Path(__file__).resolve().parents[2] / "tools/shelf-record"
loader = importlib.machinery.SourceFileLoader("shelf_record", str(TOOL))
spec = importlib.util.spec_from_loader("shelf_record", loader)
rec = importlib.util.module_from_spec(spec)
import sys  # noqa: E402
sys.dont_write_bytecode, _was = True, sys.dont_write_bytecode
loader.exec_module(rec)
sys.dont_write_bytecode = _was

BOOT = "a" * 32
T0 = dt.datetime(2026, 12, 20, 9, 0).timestamp()


def ev(mono, unit=None, mid=None, boot=BOOT, **more):
    return {"USER_UNIT": unit, "MESSAGE_ID": mid, "mono": mono, "t": T0 + mono, "boot": boot, "MESSAGE": "", **more}


def login(at=20):
    return [ev(at, rec.KWIN, rec.STARTED), ev(at, rec.SHELL, rec.STARTED),
            ev(at, rec.PLASMA, rec.STARTED, MESSAGE="KDE Plasma Workspace skipped, unmet condition check ConditionEnvironment=!SHELF_SESSION=1")]


def logout(at):
    return [ev(at, rec.SHELL, rec.STOPPING), ev(at + 1, rec.KWIN, rec.STOPPING), ev(at + 1, rec.KWIN, rec.STOPPED)]


def dump(at, exe, unit):
    return ev(at, COREDUMP_EXE=exe, COREDUMP_CGROUP="/user.slice/user@1000.service/app.slice/" + unit, COREDUMP_SIGNAL_NAME="SIGSEGV")


class Record(unittest.TestCase):
    def found(self, events, dumps=(), gpu=()):
        s = rec.sessions(events, lambda b: (T0 + 9000, 9000), "other", (0, 0))
        return [(i["program"], i["why"]) for i in rec.incidents(events, list(dumps), list(gpu), s)]

    def test_session_from_login_to_logout(self):
        s, = rec.sessions(login() + logout(3619), None, "other", (0, 0))
        self.assertEqual((s["seconds"], s["how"]), (3600, "logout"))

    def test_clock_set_after_login(self):
        # the clock is 7 h behind at login (20:59 on the 19th) and right 25 s later; the shell crashes in between
        hour = 3600
        s = {"boot": BOOT[:12], "mono": 20, "start": T0 + 20 - 12 * hour, "end": T0 + 7220, "seconds": 7200, "how": "logout"}
        crash = {"boot": BOOT[:12], "mono": 30, "time": T0 + 30 - 12 * hour, "program": "shelf-shell", "why": "SIGSEGV"}
        rec.set_right([s], [])
        self.assertTrue(s["clock"])
        self.assertEqual(rec.per_day([s]), {"2026-12-20": 7200})
        self.assertEqual(rec.right_time([crash], [s])[0]["time"], T0 + 30)

    def test_clock_set_back_after_login(self):
        s = {"boot": BOOT[:12], "mono": 20, "start": T0 + 20 + 25200, "end": T0 + 7220, "seconds": 7200, "how": "logout"}
        rec.set_right([s], [])
        self.assertEqual(rec.per_day([s]), {"2026-12-20": 7200})

    def test_a_sleep_is_no_clock_change_but_both_can_happen(self):
        nap = [ev(1000, mid=rec.SLEEP), {**ev(1002, mid=rec.WAKE), "t": T0 + 1002 + 5000}]
        slept = {"boot": BOOT[:12], "mono": 20, "start": T0 + 20, "end": T0 + 7220 + 5000, "seconds": 7200, "how": "logout"}
        both = {**slept, "start": T0 + 20 - 25200}
        rec.set_right([slept, both], nap)
        self.assertNotIn("clock", slept)
        self.assertEqual((both["clock"], both["slept"]), (True, 5000))
        self.assertAlmostEqual(sum(rec.per_day([both]).values()), 7200, delta=1)
        self.assertEqual(set(rec.per_day([both])), {"2026-12-20"})

    def test_plasma_login_is_another_desktop(self):
        events = [ev(20, rec.KWIN, rec.STARTED), ev(21, rec.PLASMA, rec.STARTED, MESSAGE="Started KDE Plasma Workspace.")] + logout(100)
        self.assertEqual(rec.sessions(events, None, "other", (0, 0)), [])
        self.assertEqual(rec.others(events, [], []), {"2026-12-20"})
        self.assertEqual(rec.others(login(), [], []), set())

    def test_login_that_never_became_shelf(self):
        e = ev(20, MESSAGE="New session '3' of user 'u' with class 'user' and type 'wayland'.")
        self.assertEqual(rec.others([], [e], []), {"2026-12-20"})
        self.assertEqual(rec.others([], [e], [{"boot": BOOT[:12], "mono": 21}]), set())

    def test_no_logout_means_the_computer_went_off(self):
        s, = rec.sessions(login(), lambda b: (T0 + 500, 500), "other", (0, 0))
        self.assertEqual((s["seconds"], s["how"]), (480, "off"))

    def test_logging_out_is_no_crash(self):
        exits = [ev(3621, rec.SHELL, rec.EXITED, EXIT_CODE="exited", EXIT_STATUS="255"),
                 ev(3622, "shelf-net-agent.service", rec.EXITED, EXIT_CODE="exited", EXIT_STATUS="1")]
        self.assertEqual(self.found(login() + logout(3620) + exits), [])

    def test_shell_that_exits_or_dumps_is_one_crash(self):
        e = ev(100, rec.SHELL, rec.EXITED, EXIT_CODE="dumped", EXIT_STATUS="11")
        self.assertEqual(self.found(login() + [e]), [("shelf-shell", "signal 11")])
        self.assertEqual(self.found(login() + [e], [dump(102, "/usr/bin/shelf-shell", "shelf-shell.service")]), [("shelf-shell", "signal 11")])
        self.assertEqual(self.found(login() + [ev(100, rec.SHELL, rec.EXITED, EXIT_CODE="exited", EXIT_STATUS="255")]), [("shelf-shell", "exit code 255")])

    def test_tests_and_dev_builds_do_not_count(self):
        dumps = [dump(100, "/usr/lib/xdg-desktop-portal-shelf", "hermes-fg-1.scope"), dump(300, "/usr/bin/shelf-quicklook", "perf2-open.service"),
                 dump(500, "/home/u/shelf/build/bin/shelf-shell", "shelf-shell.service"), dump(700, "/usr/lib/electron/electron", "app-shelf-x-1-1.scope")]
        self.assertEqual(self.found(login(), dumps), [])

    def test_app_opened_from_the_dock(self):
        self.assertEqual(self.found(login(), [dump(100, "/usr/bin/shelf-finder", "app-shelf-org.shelf.finder-1600-1.scope")]), [("shelf-finder", "SIGSEGV")])

    def test_kwin_takes_the_blame(self):
        """The graphics driver killed KWin's channel, KWin was restarted minutes later and the shell went with it."""
        kwin = {"_COMM": "kwin_wayland", "_PID": "99"}
        events = login() + [ev(30, **kwin), ev(400, rec.SHELL, rec.EXITED, EXIT_CODE="exited", EXIT_STATUS="255"),
                            ev(401, **{**kwin, "_PID": "120", "USER_UNIT": None, "MESSAGE": 'KWIN environment variables: QList("KWIN_RESTART_COUNT=1")'})]
        self.assertEqual(self.found(events, gpu=[ev(100, MESSAGE="nouveau 0000:01:00.0: kwin_wayland[99]: channel 7 killed!")]),
                         [("kwin_wayland", "graphics driver reset")])
        self.assertEqual(self.found(events), [("kwin_wayland", "restarted")])
        self.assertEqual(self.found(login(), gpu=[ev(100, MESSAGE="nouveau: kwin_wayland[4242]: channel 7 killed!")]), [])   # a nested one

    def test_days_across_midnight_and_sleep(self):
        s = {"boot": "b", "mono": 0, "start": T0 + 14 * 3600, "end": T0 + 16 * 3600, "seconds": 7200, "how": "logout"}   # 23:00 - 01:00
        self.assertEqual({k: round(v) for k, v in rec.per_day([s]).items()}, {"2026-12-20": 3600, "2026-12-21": 3600})
        s["seconds"] = 3600   # half of it asleep
        self.assertEqual(round(sum(rec.per_day([s]).values())), 3600)

    def test_record_file_that_is_something_else(self):
        for text in ("[]", "7", "null", '"x"', "{", '{"version": 0}'):
            with tempfile.TemporaryDirectory() as d:
                d = pathlib.Path(d)
                (d / "journalctl").write_text("#!/bin/sh\n")
                (d / "journalctl").chmod(0o755)
                (d / "data/shelf").mkdir(parents=True)
                (d / "data/shelf/record.json").write_text(text)
                env = {**os.environ, "PATH": f"{d}:/usr/bin:/bin", "XDG_DATA_HOME": str(d / "data")}
                r = subprocess.run([TOOL, "--json"], env=env, capture_output=True, text=True)
                self.assertEqual((r.returncode, r.stderr), (0, ""), text)
                self.assertEqual([f.name for f in (d / "data/shelf").iterdir()], ["record.json"])

    def summary(self, days, crash=(), other=(), today="2026-12-20"):
        noon = lambda d: dt.datetime.fromisoformat(d + "T12:00").timestamp()  # noqa: E731
        r = {"sessions": [{"boot": d, "mono": 0, "start": noon(d), "end": noon(d) + 3600, "seconds": 3600, "how": "logout"} for d in days],
             "incidents": [{"boot": d, "mono": 5, "time": noon(d), "program": "shelf-shell", "why": "SIGSEGV"} for d in crash], "others": list(other),
             "sleeps": [], "from": noon(min(days))}
        return rec.summary(r, dt.date.fromisoformat(today))

    def test_streak(self):
        two_weeks = [f"2026-12-{d:02d}" for d in range(6, 20)]
        s = self.summary(two_weeks)
        self.assertEqual((s["streak"], s["reached"]), (14, True))          # today may still come
        self.assertEqual(self.summary(two_weeks, today="2026-12-21")["streak"], 0)   # yesterday was left out
        self.assertEqual(self.summary(two_weeks, crash=["2026-12-10"])["streak"], 9)
        self.assertEqual(self.summary(two_weeks, crash=["2026-12-10"])["daysSinceCrash"], 9)
        self.assertEqual(self.summary(two_weeks, crash=["2026-12-20"])["streak"], 0)
        self.assertEqual(self.summary(two_weeks, other=["2026-12-18"])["streak"], 1)

    def test_kept_when_the_journal_forgets(self):
        """End to end with a journalctl that first has a session and later nothing."""
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d)
            now, raw = time.time(), []
            for unit, mid, ago in ((rec.KWIN, rec.STARTED, 9000), (rec.SHELL, rec.STARTED, 9000), (rec.KWIN, rec.STOPPED, 1800)):
                raw.append(json.dumps({"USER_UNIT": unit, "MESSAGE_ID": mid, "_BOOT_ID": BOOT, "_UID": str(os.getuid()), "MESSAGE": "secret text",
                                       "__REALTIME_TIMESTAMP": str(int((now - ago) * 1e6)), "__MONOTONIC_TIMESTAMP": str(int((20000 - ago) * 1e6))}))
            (d / "life").write_text("\n".join(raw) + "\n")
            (d / "journalctl").write_text(f'#!/bin/sh\ncase "$*" in *USER_UNIT=*) cat "{d}/life";; esac\n')
            (d / "journalctl").chmod(0o755)
            env = {**os.environ, "PATH": f"{d}:/usr/bin:/bin", "XDG_DATA_HOME": str(d / "data")}
            run = lambda *a: json.loads(subprocess.run([TOOL, "--json", *a], env=env, check=True, capture_output=True, text=True).stdout)  # noqa: E731
            self.assertEqual((run()["daysUsed"] > 0, run()["seconds"]), (True, 7200))
            kept = (d / "data/shelf/record.json").read_text()
            self.assertNotIn("secret", kept)
            (d / "life").write_text("")
            self.assertEqual(run()["seconds"], 7200)
            self.assertEqual(run("--rescan")["seconds"], 0)


if __name__ == "__main__":
    unittest.main()
