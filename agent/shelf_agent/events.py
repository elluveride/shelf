"""The calendar Jarvis keeps with the user: a small local list of events. No online account is asked.

    ~/.local/share/shelf/agent/calendar.sqlite3     events(id, title, place, start, end, day, last_day, created, notes, alert, told)
    ~/.local/share/shelf/agent/calendar/upcoming.json    what is on in the next weeks, for the shell's Calendar widget

An event at a time of day has `start` and `end` as Unix times; an all-day one has `day` and `last_day` as dates instead, so it stays on
its day whatever the time zone.

`alert`: a notification so many minutes before the start (an all-day event counts from nine in the morning), None for none. It takes the
way of the reminders (reminders.py, Watch): one that came due while the computer was off is told when Jarvis runs again, and until the
notification server has taken it it is tried again. `told` is the time of the last alert that is settled.

The shell never asks this daemon (that would start it): it watches the folder of upcoming.json, which is replaced as a whole whenever an
event changes, when the daemon starts and once a day.
"""
import json
import os
import sqlite3
import time
from datetime import date, datetime, timedelta
from pathlib import Path

from .reminders import Watch, when

TITLE_LIMIT = 200
HOUR = 3600
UPCOMING_DAYS = 60       # how far upcoming.json looks: that long the widget is right without the daemon
UPCOMING_LIMIT = 500
FIELDS = ("id", "title", "place", "start", "end", "day", "last_day", "created", "notes", "alert", "told")
LATER_COLUMNS = {"notes": "TEXT", "alert": "INTEGER", "told": "REAL"}     # not in the first version's table
ALERTS = (0, 5, 10, 15, 30, 60, 1440)     # minutes
DAY_ALERTS = (0, 1440)                    # all-day events: on the day, or the day before


class EventStore:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(self.path), isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, place TEXT NOT NULL, "
                        "start REAL, end REAL, day TEXT, last_day TEXT, created REAL NOT NULL)")
        there = {r[1] for r in self.db.execute("PRAGMA table_info(events)")}
        for name, kind in LATER_COLUMNS.items():
            if name not in there:
                self.db.execute(f"ALTER TABLE events ADD COLUMN {name} {kind}")
        self.on_change = lambda: None

    def close(self):
        self.db.close()

    def _select(self, where: str, *args) -> list[dict]:
        return [dict(zip(FIELDS, r)) for r in self.db.execute(f"SELECT {', '.join(FIELDS)} FROM events WHERE {where}", args)]

    def add(self, title: str, place: str, span: dict, alert: int | None = None) -> int:
        """An alert whose time is over already doesn't ring any more."""
        now = time.time()
        eid = self.db.execute("INSERT INTO events(title, place, start, end, day, last_day, created, alert, told) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                              (title, place, span.get("start"), span.get("end"), span.get("day"), span.get("last_day"), now, alert, now)).lastrowid
        self.on_change()
        return eid

    def get(self, eid: int) -> dict | None:
        return next(iter(self._select("id = ?", eid)), None)

    def delete(self, eid: int) -> bool:
        gone = self.db.execute("DELETE FROM events WHERE id = ?", (eid,)).rowcount > 0
        self.on_change()
        return gone

    def set_alert(self, eid: int, alert: int | None) -> bool:
        there = self.db.execute("UPDATE events SET alert = ?, told = ? WHERE id = ?", (alert, time.time(), eid)).rowcount > 0
        self.on_change()
        return there

    def set_told(self, eid: int, alert_time: float):
        """The alert's own time and not the clock's: that may have been hours ahead for a moment after a login."""
        self.db.execute("UPDATE events SET told = max(coalesce(told, 0), ?) WHERE id = ?", (alert_time, eid))

    def with_alert(self) -> list[dict]:
        return self._select("alert IS NOT NULL")

    def between(self, first: date, last: date) -> list[dict]:
        """Whatever touches these days, both included: by day, all-day events first."""
        lo, hi = _midnight(first), _midnight(last + timedelta(days=1))
        found = self._select("(start < ? AND (end > ? OR start >= ?)) OR (day <= ? AND last_day >= ?)", hi, lo, lo, last.isoformat(), first.isoformat())
        return sorted(found, key=lambda e: (e["day"] or datetime.fromtimestamp(e["start"]).date().isoformat(), e["start"] or 0, e["id"]))


class Calendar(Watch):
    """The store, upcoming.json beside it, and the events' alerts."""
    REST = 24 * HOUR

    def __init__(self, store: EventStore, executor):
        super().__init__(executor)
        self.store = store
        self.file = store.path.parent / "calendar" / "upcoming.json"
        self._written: str | None = None
        self._day: date | None = None
        store.on_change = self.changed

    def start(self):
        self.write()
        super().start()

    def close(self):
        super().close()
        self.store.close()

    def changed(self):
        self.write()
        super().changed()

    # -- alerts
    def waiting(self) -> list[dict]:
        if self._day != date.today():     # the watch comes by at least once a day
            self.write()
        return [{"id": e["id"], "due": alert_time(e), "event": e} for e in self.store.with_alert() if alert_time(e) > (e["told"] or 0)]

    def message(self, r):
        e = r["event"]
        over = _begins(e) < time.time() - 120 and not e["day"]
        text = span_text(e)
        return e["title"], ("It was " + text if over else text[0].upper() + text[1:]) + (f" · {e['place']}" if e["place"] else "")

    def settled(self, r):
        self.store.set_told(r["id"], r["due"])

    # -- the shell's file
    def write(self):
        """Replaced as a whole and only when something is different. A full disk must not keep an event from being added."""
        self._day = date.today()
        rows = self.store.between(self._day - timedelta(days=1), self._day + timedelta(days=UPCOMING_DAYS))[:UPCOMING_LIMIT]
        text = json.dumps({"version": 1, "events": [{"key": event_key(e), **{k: e[k] for k in ("title", "place", "start", "end", "day", "last_day")}} for e in rows]},
                          ensure_ascii=False)
        if text == self._written and self.file.exists():
            return
        tmp = self.file.with_suffix(".tmp")
        try:
            self.file.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
            tmp.unlink(missing_ok=True)
            with open(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w", encoding="utf-8") as f:
                f.write(text)
            tmp.replace(self.file)
            self._written = text
        except OSError as e:
            print(f"shelf-agent: {self.file}: {e.strerror}", flush=True)

    # -- the event's page in the Jarvis app
    def show(self, key: str) -> dict | None:
        e = self.find(key)
        return e and {"id": e["id"], "key": key, "title": e["title"], "when": span_text(e), "place": e["place"], "notes": e["notes"] or "",
                      "alert": -1 if e["alert"] is None else e["alert"], "alerts": alert_choices(e)}

    def delete(self, key: str) -> bool:
        e = self.find(key)
        return e is not None and self.store.delete(e["id"])

    def find(self, key: str) -> dict | None:
        try:
            return self.store.get(int(key))
        except (ValueError, OverflowError):
            return None


def event_key(e: dict) -> str:
    return str(e["id"])


def _begins(e: dict) -> float:
    """What alerts count from."""
    return datetime.combine(date.fromisoformat(e["day"]), datetime.min.time().replace(hour=9)).timestamp() if e["day"] else e["start"]


def alert_time(e: dict) -> float:
    if e["day"]:      # by the calendar, so nine in the morning stays nine when the clocks change
        d = datetime.combine(date.fromisoformat(e["day"]), datetime.min.time().replace(hour=9)) - timedelta(minutes=e["alert"])
        return d.timestamp()
    return e["start"] - e["alert"] * 60


def alert_words(minutes: int, all_day: bool) -> str:
    if all_day and minutes in DAY_ALERTS:
        return "1 day before, at 09:00" if minutes else "On the day, at 09:00"
    if minutes == 0:
        return "At time of event"
    for size, name in ((10080, "week"), (1440, "day"), (60, "hour")):
        if minutes % size == 0:
            return f"{minutes // size} {name}{'s' if minutes > size else ''} before"
    return f"{minutes} minutes before"


def alert_phrase(minutes: int, all_day: bool) -> str:
    """inside a sentence"""
    words = alert_words(minutes, all_day)
    return words[0].lower() + words[1:]


def alert_choices(e: dict) -> list[dict]:
    """The pop-up menu's; an imported event's own time is among them."""
    minutes = set(DAY_ALERTS if e["day"] else ALERTS) | ({e["alert"]} - {None})
    return [{"value": -1, "text": "None"}] + [{"value": m, "text": alert_words(m, bool(e["day"]))} for m in sorted(minutes)]


def _midnight(d: date) -> float:
    return datetime(d.year, d.month, d.day).timestamp()


def parse_day(text) -> date:
    return _moment(str(text).strip())[0].date()


def _moment(text: str) -> tuple[datetime, bool]:
    """(the time, whether it is a day alone)"""
    try:
        d = datetime.fromisoformat(text)
        d.timestamp()
    except (ValueError, OverflowError, OSError):
        raise ValueError(f"{text!r} isn't a time; write it like 2026-12-28T15:00, or 2026-12-28 for all day") from None
    return d, len(text) <= 10


def parse_span(start, end) -> dict:
    """What the model writes, in ISO 8601: a day alone means all day; without an end an event at a time lasts an hour. ValueError
    with words for the model if it makes no sense."""
    s, e = str(start or "").strip(), str(end or "").strip()
    if not s:
        raise ValueError("the event has no start")
    a, whole = _moment(s)
    b, whole_end = _moment(e) if e else (a, whole)
    if whole != whole_end:
        raise ValueError("start and end have to be both days, or both times")
    if whole:
        if b < a:
            raise ValueError("the event ends before it starts")
        return {"day": a.date().isoformat(), "last_day": b.date().isoformat()}
    t0, t1 = a.timestamp(), b.timestamp() if e else a.timestamp() + HOUR
    if t1 < t0:
        raise ValueError("the event ends before it starts")
    return {"start": t0, "end": t1}


def parse_alert(value, span: dict) -> int | None:
    """The tools' `alert`: minutes before, or nothing. ValueError with words for the model: a time that is over, or none we have."""
    if value is None or value == "":
        return None
    choices = DAY_ALERTS if span.get("day") else ALERTS
    if isinstance(value, bool) or not isinstance(value, (int, str)) or not str(value).isdecimal() or int(value) not in choices:
        raise ValueError(f"alert has to be one of {', '.join(map(str, choices))} (minutes before" + (", for an all-day event)" if span.get("day") else ")"))
    minutes = int(value)
    if alert_time({"day": None, "start": None, **span, "alert": minutes}) <= time.time():
        raise ValueError(f"the time for an alert {alert_phrase(minutes, bool(span.get('day')))} is over already; choose a shorter one or none")
    return minutes


def day_name(d: date) -> str:
    return when(_midnight(d)).split(" at ")[0]


def span_text(e: dict) -> str:
    """today at 15:00–16:00 | Friday, all day | Dec 30 – Jan 2, all day"""
    if e.get("day"):
        a, b = date.fromisoformat(e["day"]), date.fromisoformat(e["last_day"])
        return day_name(a) + (f" – {day_name(b)}" if b != a else "") + ", all day"
    a, b = datetime.fromtimestamp(e["start"]), datetime.fromtimestamp(e["end"])
    if a == b:
        return when(e["start"])
    return f"{when(e['start'])}–{b:%H:%M}" if a.date() == b.date() else f"{when(e['start'])} – {when(e['end'])}"
