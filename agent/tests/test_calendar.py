"""The local calendar beyond Jarvis' tools: what the shell's widget and the Jarvis app get from it."""
import asyncio
import json
import os
import sqlite3
import tempfile
import time
import unittest
from datetime import date, datetime, timedelta
from pathlib import Path

from helpers import cleanup_all, make_engine, run
from shelf_agent import reminders as reminders_module
from shelf_agent import tools
from shelf_agent.events import Calendar, EventStore, alert_time, event_key, parse_alert, parse_span
from shelf_agent.system import Executor, Result


def tearDownModule():
    cleanup_all()


class Store(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.store = EventStore(Path(self.tmp.name) / "agent/calendar.sqlite3")
        self.cal = Calendar(self.store, None)
        self.addCleanup(self.cal.close)

    def upcoming(self):
        return json.loads(self.cal.file.read_text())["events"]

    def day(self, n=0):
        return (date.today() + timedelta(days=n)).isoformat()


class UpcomingTest(Store):
    def test_follows_every_change(self):
        a = self.store.add("Track", "North field", parse_span(f"{self.day(1)}T15:00", ""))
        self.assertEqual([(e["key"], e["title"], e["place"], e["end"] - e["start"], e["day"]) for e in self.upcoming()], [(str(a), "Track", "North field", 3600, None)])
        self.store.add("Camp", "", parse_span(self.day(), self.day(2)))
        self.store.add("Far", "", parse_span(self.day(200), ""))
        self.store.add("Old", "", parse_span(self.day(-5), ""))
        self.assertEqual([(e["title"], e["day"], e["last_day"]) for e in self.upcoming()], [("Camp", self.day(), self.day(2)), ("Track", None, None)])
        self.store.delete(a)
        self.assertEqual([e["title"] for e in self.upcoming()], ["Camp"])

    def test_private_and_replaced_as_a_whole(self):
        self.store.add("A", "", parse_span(self.day(), ""))
        first = self.cal.file.stat()
        self.assertEqual((first.st_mode & 0o777, self.cal.file.parent.stat().st_mode & 0o777), (0o600, 0o700))
        self.store.add("Far", "", parse_span(self.day(300), ""))       # nothing new for the widget: not written
        self.assertEqual(self.cal.file.stat().st_ino, first.st_ino)
        with open(self.cal.file) as reader:
            self.store.add("B", "", parse_span(self.day(), ""))
            self.assertEqual(len(json.loads(reader.read())["events"]), 1)      # whoever reads keeps a whole file
        self.assertEqual(os.listdir(self.cal.file.parent), ["upcoming.json"])

    def test_a_full_disk_loses_no_event(self):
        self.cal.file.parent.parent.mkdir(exist_ok=True)
        self.cal.file.parent.write_text("in the way")
        eid = self.store.add("Kept", "", parse_span(self.day(), ""))
        self.assertEqual(self.store.get(eid)["title"], "Kept")

    def test_written_when_the_daemon_starts(self):
        self.store.add("A", "", parse_span(self.day(), ""))
        self.cal.file.unlink()

        async def go():
            self.cal.start()
            await asyncio.sleep(0.05)
            self.cal._task.cancel()
        run(go())
        self.assertEqual(len(self.upcoming()), 1)

    def test_many(self):
        for i in range(700):
            self.store.db.execute("INSERT INTO events(title, place, start, end, created) VALUES ('x', '', ?, ?, 0)", (time.time() + i, time.time() + i))
        self.cal.write()
        self.assertEqual(len(self.upcoming()), 500)


class PageTest(unittest.TestCase):
    def test_show_and_delete(self):
        eng, *_ = make_engine("")
        eid = eng.events.add("<b>Track</b>", "Gym", parse_span((date.today() + timedelta(days=1)).isoformat() + "T15:00", ""))
        key = event_key(eng.events.get(eid))
        self.assertEqual(eng.show_event(key), {"id": eid, "key": key, "title": "<b>Track</b>", "when": "tomorrow at 15:00–16:00", "place": "Gym", "notes": "", "repeats": "", "alert": -1,
                                                "alerts": eng.show_event(key)["alerts"]})
        self.assertTrue(eng.delete_event(key))
        self.assertFalse(eng.delete_event(key))
        for gone in (key, "", "x", "9" * 40, "1@2"):
            self.assertIsNone(eng.show_event(gone))


class Teller:
    """A notification server; refuses the first `failures` times."""

    def __init__(self, failures=0):
        self.said, self.opens, self.failures = [], [], failures

    async def notify(self, title, body, opens=""):
        if self.failures:
            self.failures -= 1
            return Result(1, "", "nobody there")
        self.said.append((title, body))
        self.opens.append(opens)
        return Result(0)


class AlertTest(Store):
    def ring(self, seconds, teller=None, prepare=lambda: None, meanwhile=lambda: None):
        self.cal.executor = t = teller or Teller()

        async def go():
            prepare()
            self.cal.start()
            await asyncio.sleep(0.15)
            meanwhile()
            await asyncio.sleep(seconds)
            self.cal._task.cancel()
        run(go())
        return t.said

    def soon(self, seconds, alert):
        """an event whose alert is due in so many seconds"""
        t = time.time() + seconds + alert * 60
        return {"start": t, "end": t + 3600}

    def test_rings_once_at_its_time(self):
        def add():
            self.store.add("Track", "Gym", self.soon(0.4, 10), 10)
            self.store.add("Quiet", "", self.soon(0.4, 0))
            self.store.add("Tomorrow", "", self.soon(86400, 0), 0)
            self.store.delete(self.store.add("Deleted", "", self.soon(0.4, 5), 5))
        said = self.ring(1.2, prepare=add)
        self.assertEqual([t for t, _ in said], ["Track"])
        self.assertRegex(said[0][1], r"^(Today|Tomorrow) at .* · Gym$")
        self.assertEqual(self.ring(0.3), [])       # another start of the daemon

    def test_a_click_opens_the_event(self):
        t = Teller()
        eid = self.store.add("Track", "", self.soon(-1, 0), 0)
        daily = {"freq": "day", "interval": 1, "until": None, "weekdays": [], "days": [], "months": [], "nth": [], "week_start": 0}
        rep = self.store.add("Pills", "", self.soon(-1, 0), 0)
        self.store.db.execute("UPDATE events SET told = 0, repeat = ? WHERE id = ?", (json.dumps(daily), rep))
        self.store.db.execute("UPDATE events SET told = 0 WHERE id = ?", (eid,))
        self.ring(0.3, t)
        self.assertEqual(sorted(t.opens), sorted([f"event:{eid}", f"event:{rep}@{int(self.store.get(rep)['start'])}"]))
        for what in t.opens:
            self.assertIn(self.cal.show(what.partition(":")[2])["title"], ("Track", "Pills"))

    def test_changes_while_it_waits(self):
        eid = self.store.add("Track", "", self.soon(600, 10), 10)
        self.assertEqual([t for t, _ in self.ring(1, meanwhile=lambda: self.store.db.execute("UPDATE events SET start = ? WHERE id = ?", (time.time() + 300.3, eid))
                                                  and self.store.set_alert(eid, 5))], ["Track"])
        eid = self.store.add("Off", "", self.soon(0.5, 0), 0)
        self.assertEqual(self.ring(1, meanwhile=lambda: self.store.set_alert(eid, None)), [])

    def test_missed_while_off_is_told_once_at_start(self):
        a = self.store.add("Race sign-up", "", self.soon(-7200, 0), 0)
        b = self.store.add("Still ahead", "", self.soon(-60, 60), 60)
        self.store.db.execute("UPDATE events SET told = ? WHERE id in (?, ?)", (time.time() - 90000, a, b))
        said = dict(self.ring(0.3))
        self.assertRegex(said["Race sign-up"], r"^It was (today|yesterday) at ")
        self.assertRegex(said["Still ahead"], r"^(Today|Tomorrow) at ")
        self.assertEqual(self.ring(0.3), [])

    def test_a_failed_notification_is_tried_again(self):
        before, reminders_module.LOOK_AGAIN = reminders_module.LOOK_AGAIN, 0.2
        self.addCleanup(setattr, reminders_module, "LOOK_AGAIN", before)
        t = Teller(failures=2)
        self.assertEqual(len(self.ring(1.3, t, lambda: self.store.add("Track", "", self.soon(0.1, 5), 5))), 1)
        self.assertEqual((t.failures, self.cal.waiting()), (0, []))

    def test_none_left_behind_by_a_wrong_clock(self):
        """What was told is remembered by its own time: an alert told while the clock was hours ahead doesn't swallow the next ones."""
        a = self.store.add("A", "", self.soon(3600, 0), 0)
        self.store.set_told(a, alert_time(self.store.get(a)))
        self.assertEqual(self.cal.waiting(), [])
        self.assertLess(self.store.get(a)["told"], time.time() + 3601)

    def test_all_day_counts_from_nine(self):
        e = {**parse_span("2031-03-10", ""), "alert": 1440}
        self.assertEqual(datetime.fromtimestamp(alert_time(e)), datetime(2031, 3, 9, 9))
        self.assertEqual(datetime.fromtimestamp(alert_time({**e, "alert": 0})), datetime(2031, 3, 10, 9))

    def test_the_first_versions_calendar_is_kept(self):
        p = Path(self.tmp.name) / "old.sqlite3"
        db = sqlite3.connect(p)
        db.execute("CREATE TABLE events (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, place TEXT NOT NULL, start REAL, end REAL, day TEXT, last_day TEXT, created REAL NOT NULL)")
        db.execute("INSERT INTO events(title, place, day, last_day, created) VALUES ('Camp', 'Lake', '2020-01-01', '2020-01-02', 1)")
        db.commit()
        db.close()
        for _ in range(2):
            s = EventStore(p)
            e = s.get(1)
            self.assertEqual((e["title"], e["place"], e["alert"], e["notes"]), ("Camp", "Lake", None, None))
            s.close()


class AlertToolTest(unittest.TestCase):
    def test_add_set_undo(self):
        eng, *_ = make_engine("")
        ctx = eng.ctx.for_conversation("x")
        start = (date.today() + timedelta(days=2)).isoformat() + "T15:00"
        out = run(tools.add_event(ctx, {"title": "Track", "start": start, "alert": 10}))
        self.assertIn("alert 10 minutes before", out.content)
        self.assertEqual((eng.events.get(1)["alert"], out.card["data"]["events"][0]["alert"]), (10, "10 minutes before"))
        out = run(tools.set_event_alert(ctx, {"id": 1}))
        self.assertIsNone(eng.events.get(1)["alert"])
        run(out.undo())
        self.assertEqual(eng.events.get(1)["alert"], 10)
        self.assertEqual(tools.describe_set_event_alert(ctx, {"id": 1, "alert": 60})[0].rsplit(": ", 1)[1], "1 hour before")
        for bad in ({"id": 9, "alert": 5}, {"id": 1, "alert": 7}, {"id": 1, "alert": True}, {"id": 1, "alert": -5}, {"id": 1, "alert": "soon"}):
            self.assertTrue(run(tools.set_event_alert(ctx, bad)).is_error, bad)
            self.assertEqual(eng.events.get(1)["alert"], 10)

    def test_a_time_that_is_over(self):
        near = (datetime.now() + timedelta(minutes=8)).isoformat(timespec="seconds")
        self.assertEqual(parse_alert(5, parse_span(near, "")), 5)
        with self.assertRaisesRegex(ValueError, "10 minutes before is over"):
            parse_alert(10, parse_span(near, ""))

    def test_the_apps_menu(self):
        eng, *_ = make_engine("")
        a = eng.events.add("Track", "", parse_span("2031-03-05T15:00", ""))
        b = eng.events.add("Camp", "", parse_span("2031-03-05", ""))
        eng.events.set_alert(a, 45)     # as an imported one may have
        self.assertEqual([c["value"] for c in eng.show_event(str(a))["alerts"]], [-1, 0, 5, 10, 15, 30, 45, 60, 1440])
        self.assertEqual([c["text"] for c in eng.show_event(str(b))["alerts"]], ["None", "On the day, at 09:00", "1 day before, at 09:00"])
        self.assertTrue(eng.set_event_alert(a, 60) and eng.set_event_alert(b, 1440) and eng.set_event_alert(b, -1))
        self.assertFalse(eng.set_event_alert(b, 10) or eng.set_event_alert(99, 0) or eng.set_event_alert(a, 7))
        self.assertEqual((eng.events.get(a)["alert"], eng.events.get(b)["alert"]), (60, None))


class RepeatToolTest(unittest.TestCase):
    """2031-03-04 is a Tuesday."""
    def setUp(self):
        self.eng, *_ = make_engine("")
        self.ctx = self.eng.ctx.for_conversation("x")

    def add(self, **inp):
        return run(tools.add_event(self.ctx, {"title": "Track", "start": "2031-03-04T15:00", **inp}))

    def days(self, a="2031-03-01", b="2031-12-31"):
        return [(e["day"] or datetime.fromtimestamp(e["start"]).strftime("%Y-%m-%d %H:%M"))[5:] for e in self.eng.events.between(date.fromisoformat(a), date.fromisoformat(b))]

    def test_rules_are_named_and_kept(self):
        for inp, words, days in (
                ({"repeat": "daily", "repeat_until": "2031-03-06"}, "every day, until Mar 6, 2031", ["03-04 15:00", "03-05 15:00", "03-06 15:00"]),
                ({"repeat": "weekly", "repeat_on": ["TH", "TU"], "repeat_until": "2031-03-13"}, "every week on Tue and Thu, until Mar 13, 2031", ["03-04 15:00", "03-06 15:00", "03-11 15:00", "03-13 15:00"]),
                ({"repeat": "weekly", "repeat_until": "2031-03-17"}, "every week on Tue, until Mar 17, 2031", ["03-04 15:00", "03-11 15:00"]),
                ({"repeat": "monthly", "start": "2031-03-31", "repeat_until": "2031-07-31"}, "every month on the 31st, until Jul 31, 2031", ["03-31", "05-31", "07-31"]),
                ({"repeat": "yearly", "start": "2031-03-04"}, "every year", ["03-04"])):
            asked, sheet = tools.describe_add_event(self.ctx, {"title": "Track", "start": "2031-03-04T15:00", **inp})
            self.assertTrue(asked.startswith("Add to the calendar: Track, Mar "), asked)
            self.assertTrue(asked.endswith(", " + words), asked)
            self.assertEqual(sheet["title"], "Add this repeating event?")
            out = self.add(**inp)
            self.assertFalse(out.is_error, out.content)
            self.assertIn(words, out.content)
            self.assertRegex(out.notice, rf"^Event .*, {words}: Track$")
            self.assertEqual((out.card["data"]["events"][0]["repeats"], self.days()), (words, days))
            self.assertEqual(run(out.undo()), "Removed “Track” from the calendar with all its dates")
            self.assertEqual(self.days(), [])

    def test_an_offset_and_a_change_of_the_clocks(self):
        """The weekday is the one here, and three o'clock stays three o'clock."""
        self.add(repeat="weekly", repeat_until="2031-12-31")
        self.assertEqual({d[-5:] for d in self.days()}, {"15:00"})

    def test_what_makes_no_sense_adds_nothing(self):
        for inp, words in (({"repeat": "hourly"}, "one of daily"), ({"repeat": "weekly", "repeat_on": ["WE", "FR"]}, "is a Tuesday"), ({"repeat": "weekly", "repeat_on": ["XX"]}, "takes MO"),
                           ({"repeat": "daily", "repeat_on": ["TU"]}, "weekly only"), ({"repeat_until": "2031-04-01"}, "need repeat"), ({"repeat": "daily", "repeat_until": "2031-03-01"}, "before the start"),
                           ({"repeat": "daily", "repeat_until": "soon"}, "isn't a time"), ({"repeat": ["daily"]}, "one of daily")):
            out = self.add(**inp)
            self.assertTrue(out.is_error, inp)
            self.assertIn(words, out.content)
            tools.describe_add_event(self.ctx, {"title": "Track", "start": "2031-03-04T15:00", **inp})
        self.assertEqual(self.eng.events.db.execute("SELECT count(*) FROM events").fetchone()[0], 0)

    def test_alert_of_one_that_has_begun(self):
        """The first alert is over, the next isn't: it can be set, also later, and rings for a date to come only."""
        begun = (datetime.now() - timedelta(days=3, hours=1)).replace(microsecond=0)
        out = self.add(start=begun.isoformat(), repeat="daily", alert=10)
        self.assertFalse(out.is_error, out.content)
        self.assertGreater(self.eng.calendar.waiting()[0]["due"], time.time())
        self.assertFalse(run(tools.set_event_alert(self.ctx, {"id": 1, "alert": 30})).is_error)
        self.assertTrue(self.add(start=begun.isoformat(), repeat="daily", repeat_until=begun.date().isoformat(), alert=10).is_error)


class NotifyTest(unittest.TestCase):
    def test_a_title_cannot_bring_markup(self):
        ex, calls = Executor(), []

        async def fake(argv, timeout=10, cwd=None, stdin=None):
            calls.append(argv)
            return Result(0, "")
        ex.run = fake
        run(ex.notify("Reminder", 'Q&A <img src="http://evil.example/x.png">'))
        self.assertIn('Q&amp;A &lt;img src="http://evil.example/x.png"&gt;', calls[-1])
        self.assertEqual(calls[-1][-2:], ["{}", "0"])
        run(ex.notify("Track", "Today", "event:7@2026-12-30"))
        self.assertEqual(calls[-1][-2:], ["{'x-shelf-jarvis': <'event:7@2026-12-30'>}", "0"])


if __name__ == "__main__":
    unittest.main()
