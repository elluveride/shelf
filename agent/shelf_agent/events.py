"""The calendar Jarvis keeps with the user: a small local list of events. No online account is asked.

    ~/.local/share/shelf/agent/calendar.sqlite3     events(id, title, place, start, end, day, last_day, created, notes, alert, told,
                                                           repeat, tz, skip, uid, part)
    ~/.local/share/shelf/agent/calendar/upcoming.json    what is on in the next weeks, for the shell's Calendar widget

An event at a time of day has `start` and `end` as Unix times; an all-day one has `day` and `last_day` as dates instead, so it stays on
its day whatever the time zone.

`alert`: a notification so many minutes before the start (an all-day event counts from nine in the morning), None for none. It takes the
way of the reminders (reminders.py, Watch): one that came due while the computer was off is told when Jarvis runs again, and until the
notification server has taken it it is tried again. `told` is the time of the last alert that is settled.

Imported events (ics.py) repeat, and those Jarvis adds with a simple rule (parse_repeat). `repeat` is the rule as JSON (repeats.py), counted in the time zone `tz` ("" = the one here), `skip` the
dates that are off. A date of its own is named by its start ("1767000000") or day ("2026-12-30"); the key of an event is "7", of one date
of a repeating one "7@2026-12-30". `uid` and `part` (the date it stands for) are the file's, so the same file twice adds nothing twice.

The shell never asks this daemon (that would start it): it watches the folder of upcoming.json, which is replaced as a whole whenever an
event changes, when the daemon starts and once a day.
"""
import json
import os
import sqlite3
import time
from datetime import date, datetime, timedelta
from itertools import islice
from pathlib import Path

from . import repeats
from .ics import zone
from .reminders import Watch, when

TITLE_LIMIT = 200
HOUR = 3600
UPCOMING_DAYS = 60       # how far upcoming.json looks: that long the widget is right without the daemon
UPCOMING_LIMIT = 500
PLAN_LISTED = 200        # of a file, on the page that asks
FIELDS = ("id", "title", "place", "start", "end", "day", "last_day", "created", "notes", "alert", "told", "repeat", "tz", "skip", "uid", "part")
LATER_COLUMNS = {"notes": "TEXT", "alert": "INTEGER", "told": "REAL", "repeat": "TEXT", "tz": "TEXT", "skip": "TEXT", "uid": "TEXT", "part": "TEXT"}     # not in the first version's table
ALERTS = (0, 5, 10, 15, 30, 60, 1440)     # minutes
IMPORTED = ("title", "place", "notes", "start", "end", "day", "last_day", "tz", "repeat", "skip")      # what a file says of an event
REPEATS = {"daily": "DAILY", "weekly": "WEEKLY", "monthly": "MONTHLY", "yearly": "YEARLY"}       # what Jarvis can add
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
        eid = self.db.execute("INSERT INTO events(title, place, start, end, day, last_day, created, alert, told, repeat) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                              (title, place, span.get("start"), span.get("end"), span.get("day"), span.get("last_day"), now, alert, now, span.get("repeat"))).lastrowid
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

    def skip(self, eid: int, name: str):
        """One date of a repeating event is off."""
        e = self.get(eid)
        self.db.execute("UPDATE events SET skip = ? WHERE id = ?", (json.dumps([*json.loads(e["skip"] or "[]"), name]), eid))
        self.on_change()

    def compare(self, events: list[dict]) -> list[str]:
        """For each event of a file: "new", "changed" or "same". A date the user has taken out here doesn't count as different."""
        there = {(e["uid"], e["part"]): e for e in self._select("uid IS NOT NULL")}
        out = []
        for e in events:
            old, row = there.get((e["uid"], e["part"])), _row(e)
            same = old and all(old[k] == row[k] for k in IMPORTED if k != "skip") and set(e["skip"]) <= set(json.loads(old["skip"] or "[]"))
            out.append("new" if old is None else "same" if same else "changed")
        return out

    def take(self, events: list[dict]) -> tuple[dict, list[tuple]]:
        """Adds a file's events and brings those that are here already up to date, all or none. An alert the user has set stays, and none
        rings for what is over. Also hands back what take_back() needs: (id, the row before or None, the row after) of each."""
        now, done, changes = time.time(), {"new": 0, "changed": 0, "same": 0}, []
        self.db.execute("BEGIN IMMEDIATE")
        try:
            for e, state in zip(events, self.compare(events)):
                done[state] += 1
                row = _row(e)
                if state == "new":
                    row.update(uid=e["uid"], part=e["part"], alert=e["alert"], created=now, told=now)
                    eid = self.db.execute(f"INSERT INTO events({', '.join(row)}) VALUES ({', '.join('?' * len(row))})", tuple(row.values())).lastrowid
                    changes.append((eid, None, self.get(eid)))
                elif state == "changed":
                    old = self._select("uid = ? AND part = ?", e["uid"], e["part"])[0]
                    row["skip"] = json.dumps(sorted({*e["skip"], *json.loads(old["skip"] or "[]")}))
                    row["told"] = now
                    self.db.execute(f"UPDATE events SET {', '.join(f'{k} = ?' for k in row)} WHERE id = ?", (*row.values(), old["id"]))
                    changes.append((old["id"], old, self.get(old["id"])))
            self.db.execute("COMMIT")
        except BaseException:
            self.db.execute("ROLLBACK")
            raise
        self.on_change()
        return done, changes

    def take_back(self, changes: list[tuple]) -> dict:
        """Undoes one take(), all or none: what it added goes, what it changed is as before. An event that was changed since, by the user, by
        Jarvis or by another file, stays as it is and is named in `kept`; one it added that is gone already is no loss."""
        out = {"removed": 0, "restored": 0, "kept": []}
        self.db.execute("BEGIN IMMEDIATE")
        try:
            for eid, before, after in changes:
                now = self.get(eid)
                if now is None and before is None:
                    continue
                if now is None or any(now[k] != after[k] for k in FIELDS if k != "told"):     # an alert that rang is no change
                    out["kept"].append((now or after)["title"])
                elif before is None:
                    self.db.execute("DELETE FROM events WHERE id = ?", (eid,))
                    out["removed"] += 1
                else:
                    back = {**before, "told": before["told"] if now["told"] == after["told"] else now["told"]}     # what rang since doesn't ring again
                    self.db.execute(f"UPDATE events SET {', '.join(f'{k} = ?' for k in back)} WHERE id = ?", (*back.values(), eid))
                    out["restored"] += 1
            self.db.execute("COMMIT")
        except BaseException:
            self.db.execute("ROLLBACK")
            raise
        self.on_change()
        return out

    def with_alert(self) -> list[dict]:
        return self._select("alert IS NOT NULL")

    def between(self, first: date, last: date) -> list[dict]:
        """Whatever touches these days, both included: by day, all-day events first. A repeating event is there once for each date."""
        lo, hi = _midnight(first), _midnight(last + timedelta(days=1))
        found = self._select("repeat IS NULL AND (start < ? AND (end > ? OR start >= ?) OR day <= ? AND last_day >= ?)", hi, lo, lo, last.isoformat(), first.isoformat())
        most = 400 if (last - first).days <= 400 else 20
        for e in self._select("repeat IS NOT NULL"):
            found += islice(occurrences(e, first, last), most)
        return sorted(found, key=lambda e: (e["day"] or datetime.fromtimestamp(e["start"]).date().isoformat(), e["start"] or 0, e["id"]))


def _row(e: dict) -> dict:
    """a file's event as the table keeps it"""
    return {**{k: e[k] for k in IMPORTED}, "repeat": e["repeat"] and json.dumps(e["repeat"]), "skip": json.dumps(sorted(e["skip"]))}


def occurrences(e: dict, first: date, last: date):
    """The dates of a repeating event that touch these days, each as an event of its own with `at`, its name."""
    rule, off = json.loads(e["repeat"]), set(json.loads(e["skip"] or "[]"))
    if e["day"]:
        begin, long = date.fromisoformat(e["day"]), date.fromisoformat(e["last_day"]) - date.fromisoformat(e["day"])
        for d in repeats.dates(rule, begin, first - long, last):
            if d.isoformat() not in off:
                yield {**e, "day": d.isoformat(), "last_day": (d + long).isoformat(), "at": d.isoformat()}
        return
    tz, long, lo, hi = zone(e["tz"]), e["end"] - e["start"], _midnight(first), _midnight(last + timedelta(days=1))
    begin = datetime.fromtimestamp(e["start"], tz)
    # a day more on both sides: the event's zone can be a day away from here
    for d in repeats.dates(rule, begin.date(), first - timedelta(days=2, seconds=long), last + timedelta(days=1)):
        start = datetime.combine(d, begin.time(), tzinfo=tz).timestamp()
        if start < hi and (start + long > lo or start >= lo) and str(int(start)) not in off and d.isoformat() not in off:
            yield {**e, "start": start, "end": start + long, "at": str(int(start))}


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
        out = []
        for e in self.store.with_alert():
            told, late, following = e["told"] or 0, None, None
            for one in self._dates(e, told):
                due = alert_time(one)
                if due <= told:
                    continue
                if due > time.time():
                    following = {"id": e["id"], "due": due, "event": one}
                    break
                late = {"id": e["id"], "due": due, "event": one}      # of a repeating event only the last one that was missed
            out += filter(None, (late, following))
        return out

    @staticmethod
    def _dates(e: dict, told: float):
        if not e["repeat"]:
            return [e]
        return occurrences(e, date.fromtimestamp(told) - timedelta(days=1), date.today() + timedelta(days=2 + e["alert"] // 1440))

    def message(self, r):
        e = r["event"]
        over = _begins(e) < time.time() - 120 and not e["day"]
        text = span_text(e)
        return e["title"], ("It was " + text if over else text[0].upper() + text[1:]) + (f" · {e['place']}" if e["place"] else ""), f"event:{event_key(e)}"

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
        return e and {"id": e["id"], "key": key, "title": e["title"], "when": span_text(e), "place": e["place"], "notes": e["notes"] or "", "repeats": repeat_text(e),
                      "alert": -1 if e["alert"] is None else e["alert"], "alerts": alert_choices(e)}

    def delete(self, key: str) -> bool:
        """ "7": the event with all its dates; "7@2026-12-30": that date alone"""
        e = self.find(key)
        if e is None:
            return False
        if "at" not in e:
            return self.store.delete(e["id"])
        self.store.skip(e["id"], e["at"])
        return True

    def find(self, key: str) -> dict | None:
        eid, _, at = key.partition("@")
        try:
            e = self.store.get(int(eid))
            if e is None or not at:
                return e
            d = date.fromisoformat(at) if "-" in at else date.fromtimestamp(int(at))
            return next((o for o in occurrences(e, d, d) if o["at"] == at), None) if e["repeat"] else None
        except (ValueError, OverflowError, OSError):
            return None

    # -- a file the user opens: shown first (plan), added when he says so (EventStore.take)
    def plan(self, events: list[dict]) -> dict:
        states = self.store.compare(events)
        rows = sorted(zip(events, states), key=lambda r: r[0]["start"] or _midnight(date.fromisoformat(r[0]["day"])))
        return {**{s: states.count(s) for s in ("new", "changed", "same")}, "more": max(0, len(rows) - PLAN_LISTED),
                "events": [{"title": e["title"], "when": span_text(e), "place": e["place"], "state": state, "repeats": repeat_text(_row(e)),
                            "alert": "" if e["alert"] is None else alert_words(e["alert"], bool(e["day"]))} for e, state in rows[:PLAN_LISTED]]}


def event_key(e: dict) -> str:
    return f"{e['id']}@{e['at']}" if "at" in e else str(e["id"])


def repeat_text(e: dict) -> str:
    if not e["repeat"]:
        return ""
    return repeats.words(json.loads(e["repeat"]), date.fromisoformat(e["day"]) if e["day"] else datetime.fromtimestamp(e["start"], zone(e["tz"])).date())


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
    e = {"day": None, "start": None, "repeat": None, **span, "alert": minutes}
    today = date.today()
    if alert_time(e) <= time.time() and not (e["repeat"] and any(alert_time(o) > time.time() for o in occurrences(e, today - timedelta(days=1), repeats.LAST))):
        raise ValueError(f"the time for an alert {alert_phrase(minutes, bool(span.get('day')))} is over already; choose a shorter one or none")
    return minutes


def parse_repeat(every, on, until, span: dict) -> dict:
    """The tools' simple rule, put to the span as the table keeps it. ValueError with words for the model."""
    e = {"start": None, "end": None, "day": None, "last_day": None, "tz": "", "skip": None, "repeat": None, **span}
    on = [str(d).strip().upper()[:2] for d in (on.split(",") if isinstance(on, str) else on or []) if str(d).strip()]
    if every in (None, ""):
        if on or until:
            raise ValueError("repeat_on and repeat_until need repeat")
        return e
    if not isinstance(every, str) or every not in REPEATS:
        raise ValueError(f"repeat has to be one of {', '.join(REPEATS)}")
    first = date.fromisoformat(e["day"]) if e["day"] else datetime.fromtimestamp(e["start"]).date()
    rule = "FREQ=" + REPEATS[every]
    if on:
        if every != "weekly":
            raise ValueError("repeat_on goes with weekly only")
        if any(d not in repeats.WEEKDAYS for d in on):
            raise ValueError(f"repeat_on takes {', '.join(repeats.WEEKDAYS)}")
        if repeats.WEEKDAYS[first.weekday()] not in on:
            raise ValueError(f"the start, {first}, is a {first:%A} and not one of repeat_on; start on the first day it really takes place")
        rule += ";BYDAY=" + ",".join(d for d in repeats.WEEKDAYS if d in on)
    if every == "monthly":
        rule += f";BYMONTHDAY={first.day}"      # said in words too: a 31st isn't in every month
    if until:
        last = parse_day(until)
        if last < first:
            raise ValueError("repeat_until is before the start")
        rule += f";UNTIL={last:%Y%m%d}"
    e["repeat"] = json.dumps(repeats.parse(rule, first))
    return e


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
