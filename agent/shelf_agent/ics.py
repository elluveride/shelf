"""Reads calendar files (.ics, RFC 5545) for the import the user confirms in the Jarvis app. What a file says is data: titles, places and notes
are kept as plain text and shown, nothing in a file is ever done.

A file that is too big, isn't a calendar or stops in the middle is refused as a whole (CalendarFileError, words for the user). An event that
makes no sense alone is left out, and `notes` says so, like everything else that isn't taken over as it stands.
"""
import hashlib
import os
import re
import stat
import unicodedata
from datetime import date, datetime, time, timedelta, timezone

from . import repeats

MAX_BYTES = 5 * 1024 * 1024
MAX_EVENTS = 5000
MAX_DEPTH = 8
TEXT_LIMIT = 200
NOTES_LIMIT = 4000
MAX_ALERT = 28 * 24 * 60       # minutes
YEARS = (1900, 2199)

# Outlook's names for time zones; everybody else writes the IANA name
WINDOWS_ZONES = {
    "Hawaiian Standard Time": "Pacific/Honolulu", "Alaskan Standard Time": "America/Anchorage", "Pacific Standard Time": "America/Los_Angeles",
    "US Mountain Standard Time": "America/Phoenix", "Mountain Standard Time": "America/Denver", "Central Standard Time": "America/Chicago",
    "Eastern Standard Time": "America/New_York", "US Eastern Standard Time": "America/Indiana/Indianapolis", "Atlantic Standard Time": "America/Halifax",
    "Newfoundland Standard Time": "America/St_Johns", "Canada Central Standard Time": "America/Regina", "Central Standard Time (Mexico)": "America/Mexico_City",
    "SA Pacific Standard Time": "America/Bogota", "E. South America Standard Time": "America/Sao_Paulo", "Argentina Standard Time": "America/Argentina/Buenos_Aires",
    "UTC": "UTC", "Coordinated Universal Time": "UTC", "Greenwich Standard Time": "Atlantic/Reykjavik", "GMT Standard Time": "Europe/London",
    "W. Europe Standard Time": "Europe/Berlin", "Central Europe Standard Time": "Europe/Budapest", "Romance Standard Time": "Europe/Paris",
    "Central European Standard Time": "Europe/Warsaw", "GTB Standard Time": "Europe/Bucharest", "E. Europe Standard Time": "Europe/Chisinau",
    "FLE Standard Time": "Europe/Kyiv", "Turkey Standard Time": "Europe/Istanbul", "Israel Standard Time": "Asia/Jerusalem", "Egypt Standard Time": "Africa/Cairo",
    "South Africa Standard Time": "Africa/Johannesburg", "Russian Standard Time": "Europe/Moscow", "Arab Standard Time": "Asia/Riyadh",
    "Arabian Standard Time": "Asia/Dubai", "Pakistan Standard Time": "Asia/Karachi", "India Standard Time": "Asia/Kolkata", "SE Asia Standard Time": "Asia/Bangkok",
    "China Standard Time": "Asia/Shanghai", "Singapore Standard Time": "Asia/Singapore", "Taipei Standard Time": "Asia/Taipei", "W. Australia Standard Time": "Australia/Perth",
    "Tokyo Standard Time": "Asia/Tokyo", "Korea Standard Time": "Asia/Seoul", "AUS Eastern Standard Time": "Australia/Sydney", "E. Australia Standard Time": "Australia/Brisbane",
    "Cen. Australia Standard Time": "Australia/Adelaide", "New Zealand Standard Time": "Pacific/Auckland"}


class CalendarFileError(Exception):
    pass


def read(path: str) -> bytes:
    """The file's bytes. A pipe or a device is refused without waiting for it, and never more is read than an import may have."""
    try:
        fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_CLOEXEC)
    except OSError as e:
        raise CalendarFileError(f"The file can't be opened: {e.strerror}.") from None
    if not stat.S_ISREG(os.fstat(fd).st_mode):
        os.close(fd)
        raise CalendarFileError("This isn't a calendar file.")
    with os.fdopen(fd, "rb") as f:
        try:
            data = f.read(MAX_BYTES + 1)
        except OSError as e:
            raise CalendarFileError(f"The file can't be read: {e.strerror}.") from None
    if len(data) > MAX_BYTES:
        raise CalendarFileError(f"The file is too big for a calendar (more than {MAX_BYTES // 1024 // 1024} MB).")
    return data


def _lines(data: bytes) -> list[str]:
    try:
        text = data.decode("utf-8-sig")
    except UnicodeDecodeError:
        text = data.decode("cp1252", errors="replace")
    out: list[list[str]] = []
    for line in text.replace("\r\n", "\n").replace("\r", "\n").split("\n"):
        if line[:1] in (" ", "\t") and out:
            out[-1].append(line[1:])      # a long line goes on
        elif line:
            out.append([line])
    return ["".join(parts) for parts in out]


def _split(text: str, sep: str, most: int = -1) -> list[str]:
    """at `sep` outside double quotes"""
    out, begin, quoted = [], 0, False
    for m in re.finditer(f'["{sep}]', text):
        if m[0] == '"':
            quoted = not quoted
        elif not quoted:
            out.append(text[begin:m.start()])
            begin = m.end()
            if len(out) == most:
                break
    return [*out, text[begin:]]


def _property(line: str) -> tuple[str, dict, str]:
    head, *value = _split(line, ":", 1)
    if not value:
        raise ValueError(line[:40])
    name, *params = _split(head, ";")
    pairs = (p.partition("=") for p in params)
    return name.strip().upper(), {k.strip().upper(): v.strip().strip('"') for k, _, v in pairs}, value[0]


def clean(text: str, limit: int = TEXT_LIMIT, lines: bool = False) -> str:
    """Unescaped plain text. Control characters go, and those that turn the direction of the text around: a title must read as what it is."""
    text = re.sub(r"\\([nN,;\\])", lambda m: "\n" if m[1] in "nN" else m[1], text)
    text = "".join(c for c in text if c in "\n\t" or unicodedata.category(c) not in ("Cc", "Cs", "Co") and c not in "\u200e\u200f\u061c\u202a\u202b\u202c\u202d\u202e\u2066\u2067\u2068\u2069")
    if not lines:
        return " ".join(text.split())[:limit]
    return re.sub(r"\n{3,}", "\n\n", text).strip()[:limit]


class _Part:
    def __init__(self, name: str):
        self.name, self.props, self.parts = name, [], []

    def get(self, name: str) -> tuple[dict, str] | None:
        return next(((p, v) for n, p, v in self.props if n == name), None)

    def value(self, name: str) -> str:
        return (self.get(name) or ({}, ""))[1].strip()


def _tree(data: bytes) -> list[_Part]:
    if b"BEGIN:VCALENDAR" not in data[:4096].upper():
        raise CalendarFileError("This isn't a calendar file.")
    broken = CalendarFileError("The file is damaged: a part of it is missing.")
    stack, done, events = [_Part("")], [], 0
    for line in _lines(data):
        try:
            name, params, value = _property(line)
        except ValueError:
            continue
        if name == "BEGIN":
            part = _Part(value.strip().upper())
            events += part.name == "VEVENT"
            if events > MAX_EVENTS:
                raise CalendarFileError(f"There are more than {MAX_EVENTS} events in this file, too many to add at once.")
            if len(stack) > MAX_DEPTH:
                raise broken
            stack[-1].parts.append(part)
            stack.append(part)
        elif name == "END":
            if len(stack) < 2 or stack[-1].name != value.strip().upper():
                raise broken
            part = stack.pop()
            if part.name == "VCALENDAR":
                done.append(part)
        elif len(stack) > 1:
            stack[-1].props.append((name, params, value))
    if len(stack) != 1 or not done:
        raise broken
    return done


class _Zones:
    """What a TZID of this file means: an IANA name, a fixed "+05:30", or None (unknown, taken as the time here)."""

    def __init__(self, cal: _Part):
        self.known, self.unknown = {}, set()
        self.own = {p.value("TZID"): p for p in cal.parts if p.name == "VTIMEZONE"}

    def find(self, tzid: str) -> str | None:
        if tzid not in self.known:
            self.known[tzid] = self._find(tzid)
            if self.known[tzid] is None:
                self.unknown.add(clean(tzid, 60))
        return self.known[tzid]

    def _find(self, tzid: str) -> str | None:
        own = self.own.get(tzid)
        names = [tzid, WINDOWS_ZONES.get(tzid, ""), *(["/".join(tzid.split("/")[-n:]) for n in (3, 2)]), own.value("X-LIC-LOCATION") if own else ""]
        for name in names:
            if re.fullmatch(r"[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+)*", name) and zone(name) is not None:
                return name
        offsets = {p.value("TZOFFSETTO") for p in own.parts} if own else set()
        if len(offsets) == 1:       # one time all year
            m = re.fullmatch(r"([+-])(\d\d)(\d\d)(\d\d)?", offsets.pop())
            if m and int(m[2]) < 24 and int(m[3]) < 60:
                return f"{m[1]}{m[2]}:{m[3]}"
        return None


def zone(name: str | None):
    """A tzinfo; None for None, "" and names nobody knows: the time here."""
    if not name:
        return None
    if m := re.fullmatch(r"([+-])(\d\d):(\d\d)", name):
        return timezone((1 if m[1] == "+" else -1) * timedelta(hours=int(m[2]), minutes=int(m[3])))
    from zoneinfo import ZoneInfo       # only who has imported something needs it
    try:
        return ZoneInfo(name)
    except (KeyError, ValueError, OSError):
        return None


def _when(params: dict, value: str, zones: _Zones) -> tuple[date | datetime, str]:
    """(a date, "") | (what the clock shows, the zone's name or "" for here)"""
    value = value.strip()
    if params.get("VALUE", "").upper() == "DATE" or re.fullmatch(r"\d{8}", value):
        d, tz = datetime.strptime(value[:8], "%Y%m%d").date(), ""
    else:
        d = datetime.strptime(value.rstrip("Zz"), "%Y%m%dT%H%M%S")
        tz = "UTC" if value[-1] in "Zz" else (zones.find(params["TZID"]) or "") if params.get("TZID") else ""
    if not YEARS[0] <= d.year <= YEARS[1]:
        raise ValueError(value)
    return d, tz


def stamp(d: datetime, tz: str) -> float:
    return d.replace(tzinfo=zone(tz)).timestamp()


def _duration(text: str) -> timedelta:
    m = re.fullmatch(r"([+-])?P(?:(\d{1,5})W)?(?:(\d{1,6})D)?(?:T(?:(\d{1,7})H)?(?:(\d{1,8})M)?(?:(\d{1,9})S)?)?", text.strip().upper())
    if not m or not any(m.groups()[1:]):
        raise ValueError(text)
    w, d, h, mi, s = (int(x or 0) for x in m.groups()[1:])
    return (-1 if m[1] == "-" else 1) * timedelta(weeks=w, days=d, hours=h, minutes=mi, seconds=s)


def _alert(event: _Part) -> int | None:
    """Minutes before the start: the first alarm that is one."""
    for alarm in event.parts:
        trigger = alarm.get("TRIGGER") if alarm.name == "VALARM" else None
        if trigger and alarm.value("ACTION").upper() in ("DISPLAY", "AUDIO", "") and trigger[0].get("RELATED", "START").upper() == "START":
            try:
                before = -_duration(trigger[1]).total_seconds() / 60
            except (ValueError, OverflowError):
                continue
            if 0 <= before <= MAX_ALERT:
                return int(before)
    return None


def _event(p: _Part, zones: _Zones) -> dict:
    begin = p.get("DTSTART")
    if begin is None:
        raise ValueError("no start")
    a, tz = _when(*begin, zones)
    timed = isinstance(a, datetime)
    e = {"title": clean(p.value("SUMMARY")) or "Untitled event", "place": clean(p.value("LOCATION")), "notes": clean(p.value("DESCRIPTION"), NOTES_LIMIT, lines=True),
         "start": None, "end": None, "day": None, "last_day": None, "tz": tz, "repeat": None, "skip": [], "part": "", "alert": _alert(p), "odd": False}
    finish = p.get("DTEND")
    if timed:
        e["start"] = stamp(a, tz)
        if finish:
            b, btz = _when(*finish, zones)
            e["end"] = stamp(b if isinstance(b, datetime) else datetime.combine(b, time()), btz)
        else:
            e["end"] = e["start"] + (_duration(p.value("DURATION")).total_seconds() if p.get("DURATION") else 0)
        if e["end"] < e["start"] or datetime.fromtimestamp(e["end"]).year > YEARS[1] + 1:
            raise ValueError("ends before it starts, or never")
    else:
        b = _when(*finish, zones)[0] if finish else a + _duration(p.value("DURATION")) if p.get("DURATION") else a
        b = b.date() if isinstance(b, datetime) else b
        e["day"], e["last_day"] = a.isoformat(), max(a, b - timedelta(days=1)).isoformat()
        if b < a or b.year > YEARS[1]:
            raise ValueError("ends before it starts")
    if p.get("RRULE"):
        try:
            if sum(n == "RRULE" for n, _, _ in p.props) > 1:
                raise repeats.Unsupported("two rules")
            e["repeat"] = repeats.parse(p.value("RRULE"), a, zone(tz))
        except repeats.Unsupported:
            e["odd"] = True
    e["odd"] = e["odd"] or p.get("RDATE") is not None
    for name, params, value in p.props:
        if name == "EXDATE":
            for one in value.split(","):
                e["skip"].append(occurrence(*_when(params, one, zones)))
    if p.get("RECURRENCE-ID"):
        e["part"] = occurrence(*_when(*p.get("RECURRENCE-ID"), zones))
        e["repeat"] = None
    return e


def occurrence(d: date | datetime, tz: str) -> str:
    """Names one date of a repeating event: its day, or its start as a Unix time."""
    return str(int(stamp(d, tz))) if isinstance(d, datetime) else d.isoformat()


def parse(data: bytes) -> dict:
    """{"events": [...], "notes": ["..."]}; every event has a `uid`, a changed date of a repeating one also a `part`."""
    events, bad, cancelled, odd, others, unknown = {}, 0, 0, 0, 0, set()
    for cal in _tree(data):
        zones = _Zones(cal)
        for p in cal.parts:
            if p.name != "VEVENT":
                others += p.name in ("VTODO", "VJOURNAL")
                continue
            try:
                e = _event(p, zones)
            except (ValueError, OverflowError, OSError, IndexError):
                bad += 1
                continue
            named = p.value("UID")
            e["uid"] = named[:500] or "shelf-" + hashlib.sha256(repr((e["title"], e["place"], e["start"], e["day"])).encode()).hexdigest()[:32]
            if p.value("STATUS").upper() == "CANCELLED" or cal.value("METHOD").upper() == "CANCEL":
                cancelled += 1
                if e["part"]:       # one date of a series is off: the series is there without it
                    events.setdefault((e["uid"], e["part"]), None)
                continue
            odd += e.pop("odd")
            events[e["uid"], e["part"]] = e
        unknown |= zones.unknown
    for uid, part in events:
        if part and events.get((uid, "")) and part not in events[uid, ""]["skip"]:
            events[uid, ""]["skip"].append(part)
    notes = []
    if bad:
        notes.append("1 event can't be read and is left out." if bad == 1 else f"{bad} events can't be read and are left out.")
    if cancelled:
        notes.append("1 event was cancelled and is left out." if cancelled == 1 else f"{cancelled} events were cancelled and are left out.")
    if odd:
        notes.append("1 event repeats in a way Shelf doesn't know: only its first date is added." if odd == 1 else
                     f"{odd} events repeat in a way Shelf doesn't know: only their first dates are added.")
    if others:
        notes.append("Tasks and journal entries are left out.")
    if unknown:
        notes.append(f"Unknown time zone, taken as the time here: {', '.join(sorted(unknown)[:3])}.")
    return {"events": [e for e in events.values() if e], "notes": notes}
