"""The calendar Jarvis keeps with the user: a small local list of events. Shelf has no other (the Calendar widget draws the month only),
and no online account is asked.

    ~/.local/share/shelf/agent/calendar.sqlite3     events(id, title, place, start, end, day, last_day, created)

An event at a time of day has `start` and `end` as Unix times; an all-day one has `day` and `last_day` as dates instead, so it stays on
its day whatever the time zone. No notification comes: that is what reminders are for.
"""
import sqlite3
import time
from datetime import date, datetime, timedelta
from pathlib import Path

from .reminders import when

TITLE_LIMIT = 200
HOUR = 3600
FIELDS = ("id", "title", "place", "start", "end", "day", "last_day", "created")


class EventStore:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(self.path), isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, place TEXT NOT NULL, "
                        "start REAL, end REAL, day TEXT, last_day TEXT, created REAL NOT NULL)")

    def close(self):
        self.db.close()

    def _select(self, where: str, *args) -> list[dict]:
        return [dict(zip(FIELDS, r)) for r in self.db.execute(f"SELECT {', '.join(FIELDS)} FROM events WHERE {where}", args)]

    def add(self, title: str, place: str, span: dict) -> int:
        return self.db.execute("INSERT INTO events(title, place, start, end, day, last_day, created) VALUES (?, ?, ?, ?, ?, ?, ?)",
                               (title, place, span.get("start"), span.get("end"), span.get("day"), span.get("last_day"), time.time())).lastrowid

    def get(self, eid: int) -> dict | None:
        return next(iter(self._select("id = ?", eid)), None)

    def delete(self, eid: int) -> bool:
        return self.db.execute("DELETE FROM events WHERE id = ?", (eid,)).rowcount > 0

    def between(self, first: date, last: date) -> list[dict]:
        """Whatever touches these days, both included: by day, all-day events first."""
        lo, hi = _midnight(first), _midnight(last + timedelta(days=1))
        found = self._select("(start < ? AND (end > ? OR start >= ?)) OR (day <= ? AND last_day >= ?)", hi, lo, lo, last.isoformat(), first.isoformat())
        return sorted(found, key=lambda e: (e["day"] or datetime.fromtimestamp(e["start"]).date().isoformat(), e["start"] or 0, e["id"]))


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
