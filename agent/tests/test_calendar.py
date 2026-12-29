"""The local calendar beyond Jarvis' tools: what the shell's widget and the Jarvis app get from it."""
import asyncio
import json
import os
import tempfile
import time
import unittest
from datetime import date, timedelta
from pathlib import Path

from helpers import cleanup_all, make_engine, run
from shelf_agent.events import Calendar, EventStore, event_key, parse_span


def tearDownModule():
    cleanup_all()


class Store(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.store = EventStore(Path(self.tmp.name) / "agent/calendar.sqlite3")
        self.cal = Calendar(self.store)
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
        self.assertEqual(eng.show_event(key), {"id": eid, "key": key, "title": "<b>Track</b>", "when": "tomorrow at 15:00–16:00", "place": "Gym"})
        self.assertTrue(eng.delete_event(key))
        self.assertFalse(eng.delete_event(key))
        for gone in (key, "", "x", "9" * 40, "1@2"):
            self.assertIsNone(eng.show_event(gone))


if __name__ == "__main__":
    unittest.main()
