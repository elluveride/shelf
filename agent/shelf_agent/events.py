"""The calendar Jarvis keeps with the user: a small local list of events. No online account is asked.

    ~/.local/share/shelf/agent/calendar.sqlite3     events(id, title, place, start, end, day, last_day, created)
    ~/.local/share/shelf/agent/calendar/upcoming.json    what is on in the next weeks, for the shell's Calendar widget

An event at a time of day has `start` and `end` as Unix times; an all-day one has `day` and `last_day` as dates instead, so it stays on
its day whatever the time zone. No notification comes: that is what reminders are for.

The shell never asks this daemon (that would start it): it watches the folder of upcoming.json, which is replaced as a whole whenever an
event changes, when the daemon starts and once a day.
"""
import asyncio
import json
import os
import sqlite3
import time
from datetime import date, datetime, timedelta
from pathlib import Path

from .reminders import when

TITLE_LIMIT = 200
HOUR = 3600
UPCOMING_DAYS = 60       # how far upcoming.json looks: that long the widget is right without the daemon
UPCOMING_LIMIT = 500
FIELDS = ("id", "title", "place", "start", "end", "day", "last_day", "created")


class EventStore:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(self.path), isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, place TEXT NOT NULL, "
                        "start REAL, end REAL, day TEXT, last_day TEXT, created REAL NOT NULL)")
        self.on_change = lambda: None

    def close(self):
        self.db.close()

    def _select(self, where: str, *args) -> list[dict]:
        return [dict(zip(FIELDS, r)) for r in self.db.execute(f"SELECT {', '.join(FIELDS)} FROM events WHERE {where}", args)]

    def add(self, title: str, place: str, span: dict) -> int:
        eid = self.db.execute("INSERT INTO events(title, place, start, end, day, last_day, created) VALUES (?, ?, ?, ?, ?, ?, ?)",
                              (title, place, span.get("start"), span.get("end"), span.get("day"), span.get("last_day"), time.time())).lastrowid
        self.on_change()
        return eid

    def get(self, eid: int) -> dict | None:
        return next(iter(self._select("id = ?", eid)), None)

    def delete(self, eid: int) -> bool:
        gone = self.db.execute("DELETE FROM events WHERE id = ?", (eid,)).rowcount > 0
        self.on_change()
        return gone

    def between(self, first: date, last: date) -> list[dict]:
        """Whatever touches these days, both included: by day, all-day events first."""
        lo, hi = _midnight(first), _midnight(last + timedelta(days=1))
        found = self._select("(start < ? AND (end > ? OR start >= ?)) OR (day <= ? AND last_day >= ?)", hi, lo, lo, last.isoformat(), first.isoformat())
        return sorted(found, key=lambda e: (e["day"] or datetime.fromtimestamp(e["start"]).date().isoformat(), e["start"] or 0, e["id"]))


class Calendar:
    """The store, and upcoming.json beside it."""

    def __init__(self, store: EventStore):
        self.store = store
        self.file = store.path.parent / "calendar" / "upcoming.json"
        self._written: str | None = None
        self._day: date | None = None
        self._task: asyncio.Task | None = None
        store.on_change = self.changed

    def start(self):
        self.write()
        self._task = asyncio.ensure_future(self._daily())

    def close(self):
        if self._task is not None and not self._task.done():
            try:
                self._task.cancel()
            except RuntimeError:   # its loop is gone already
                pass
        self.store.close()

    def changed(self):
        self.write()

    async def _daily(self):
        from .tools import wait_through_sleep
        while True:
            await wait_through_sleep(24 * HOUR)
            self.write()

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

    def show(self, key: str) -> dict | None:
        """What the Jarvis app shows when an event is clicked in the widget."""
        e = self.find(key)
        return e and {"id": e["id"], "key": key, "title": e["title"], "when": span_text(e), "place": e["place"]}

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
