"""Repeating events: the common part of iCalendar's RRULE (RFC 5545). Every day, week, month or year, each so many of them, on these
weekdays, days of the month or months, "the second Tuesday", "the last Friday", so often or until a day. Anything else (every hour, week
numbers, ...) is not understood, and parse() says so instead of guessing.

A rule is a plain dict, kept as JSON with its event: {"freq", "interval", "until": "2027-03-01" | None, "weekdays": [[nth, 0-6]], "days",
"months", "nth", "week_start"}. A COUNT becomes `until` once, so nobody has to count from the beginning again.
"""
import calendar
import re
from datetime import date, datetime, timedelta, timezone
from itertools import count

FREQS = {"DAILY": "day", "WEEKLY": "week", "MONTHLY": "month", "YEARLY": "year"}
WEEKDAYS = ("MO", "TU", "WE", "TH", "FR", "SA", "SU")
LAST = date(2199, 12, 31)
MAX_INTERVAL = 1000
MAX_STEPS = 20_000      # a rule that never comes to a day (30 February) is given up


class Unsupported(ValueError):
    pass


def _ints(text: str, lo: int, hi: int) -> list[int]:
    out = sorted({int(x) for x in text.split(",")})
    if not out or any(not (lo <= abs(n) <= hi) for n in out):
        raise ValueError(text)
    return out


def parse(text: str, first: datetime | date, tz=None) -> dict:
    """`first`: the event's start, as its clock shows it (a date for all day). Unsupported: a rule that isn't understood in full."""
    try:
        return _parse(text, first, tz)
    except Unsupported:
        raise
    except (ValueError, OverflowError, KeyError) as e:
        raise Unsupported(str(e)) from None


def _parse(text, first, tz) -> dict:
    parts = {}
    for p in filter(None, text.strip().upper().split(";")):
        k, eq, v = p.partition("=")
        if not eq or k in parts:
            raise Unsupported(p)
        parts[k] = v
    freq = parts.pop("FREQ", "")
    if freq not in FREQS:
        raise Unsupported(freq)
    rule = {"freq": FREQS[freq], "interval": 1, "until": None, "weekdays": [], "days": [], "months": [], "nth": [], "week_start": 0}
    if "INTERVAL" in parts:
        rule["interval"] = int(parts.pop("INTERVAL"))
        if not 1 <= rule["interval"] <= MAX_INTERVAL:
            raise Unsupported("INTERVAL")
    if "WKST" in parts:
        rule["week_start"] = WEEKDAYS.index(parts.pop("WKST"))
    if "BYDAY" in parts:
        for d in parts.pop("BYDAY").split(","):
            m = re.fullmatch(r"([+-]?\d{1,2})?(MO|TU|WE|TH|FR|SA|SU)", d)
            if not m or (m[1] and not 1 <= abs(int(m[1])) <= 5):
                raise Unsupported(d)
            rule["weekdays"].append([int(m[1] or 0), WEEKDAYS.index(m[2])])
    if "BYMONTHDAY" in parts:
        rule["days"] = _ints(parts.pop("BYMONTHDAY"), 1, 31)
    if "BYMONTH" in parts:
        rule["months"] = _ints(parts.pop("BYMONTH"), 1, 12)
        if rule["months"][0] < 0:
            raise Unsupported("BYMONTH")
    if "BYSETPOS" in parts:
        rule["nth"] = _ints(parts.pop("BYSETPOS"), 1, 366)
    until, times = parts.pop("UNTIL", None), parts.pop("COUNT", None)
    if parts:
        raise Unsupported(", ".join(parts))
    nth_weekday = any(n for n, _ in rule["weekdays"])
    if (rule["freq"] in ("day", "week") and (rule["nth"] or nth_weekday)) or (rule["freq"] == "week" and rule["days"]) or \
            (rule["freq"] == "year" and rule["weekdays"] and not rule["months"]) or (nth_weekday and rule["days"]):
        raise Unsupported(text)
    day = first.date() if isinstance(first, datetime) else first
    if until is not None:
        rule["until"] = _until(until, first, tz).isoformat()
    elif times is not None:
        n = int(times)
        if n < 1:
            raise Unsupported("COUNT")
        last = None
        for i, d in enumerate(dates(rule, day, day, LAST), 1):
            last = d
            if i == n:
                rule["until"] = d.isoformat()
                break
            if i >= MAX_STEPS:
                break
        else:
            rule["until"] = (last or day).isoformat()
    return rule


def _until(text: str, first, tz) -> date:
    """The last day on which the event can still begin."""
    if len(text) == 8:
        return datetime.strptime(text, "%Y%m%d").date()
    d = datetime.strptime(text.rstrip("Z"), "%Y%m%dT%H%M%S")
    if text.endswith("Z"):
        d = d.replace(tzinfo=timezone.utc).astimezone(tz).replace(tzinfo=None)
    if isinstance(first, datetime) and d.time() < first.time().replace(tzinfo=None):
        d -= timedelta(days=1)
    return d.date()


def dates(rule: dict, first: date, lo: date, hi: date):
    """The days from lo to hi on which it begins, in order. The first is always one, whatever the rule says of it."""
    hi = min(hi, LAST, *([date.fromisoformat(rule["until"])] if rule["until"] else []))
    if lo <= first <= hi:
        yield first
    lo = max(lo, first + timedelta(days=1))
    if lo > hi:
        return
    n, freq = rule["interval"], rule["freq"]
    if freq == "day":
        k0 = (lo - first).days // n
    elif freq == "week":
        week = first - timedelta(days=(first.weekday() - rule["week_start"]) % 7)
        k0 = (lo - week).days // 7 // n
    elif freq == "month":
        month = first.year * 12 + first.month - 1
        k0 = (lo.year * 12 + lo.month - 1 - month) // n
    else:
        k0 = (lo.year - first.year) // n
    for k in count(k0):
        if k - k0 > MAX_STEPS:
            return
        if freq == "day":
            ahead = k * n
            begins = first + timedelta(days=ahead) if ahead <= (hi - first).days else None
            found = [begins] if begins and _fits(rule, begins) else []
        elif freq == "week":
            ahead = 7 * k * n
            begins = week + timedelta(days=ahead) if ahead <= (hi - week).days else None
            days = sorted({(w - rule["week_start"]) % 7 for _, w in rule["weekdays"]} or {(first - week).days})
            found = [d for d in (begins + timedelta(days=x) for x in days) if not rule["months"] or d.month in rule["months"]] if begins else []
        elif freq == "month":
            y, m = divmod(month + k * n, 12)
            begins = date(y, m + 1, 1) if y <= hi.year else None
            found = _in_month(rule, first, y, m + 1) if begins and (not rule["months"] or m + 1 in rule["months"]) else []
        else:
            y = first.year + k * n
            begins = date(y, 1, 1) if y <= hi.year else None
            found = [d for m in rule["months"] or (range(1, 13) if rule["days"] else [first.month]) for d in _in_month(rule, first, y, m)] if begins else []
        if begins is None or begins > hi:
            return
        if rule["nth"]:
            found = sorted({found[i - 1 if i > 0 else i] for i in rule["nth"] if abs(i) <= len(found)})
        for d in found:
            if d > hi:
                return
            if d >= lo:
                yield d


def _fits(rule, d: date) -> bool:
    size = calendar.monthrange(d.year, d.month)[1]
    return (not rule["weekdays"] or any(w == d.weekday() for _, w in rule["weekdays"])) and (not rule["months"] or d.month in rule["months"]) \
        and (not rule["days"] or d.day in rule["days"] or d.day - size - 1 in rule["days"])


def _in_month(rule, first: date, y: int, m: int) -> list[date]:
    size = calendar.monthrange(y, m)[1]
    if rule["days"] or not rule["weekdays"]:
        wanted = {d if d > 0 else size + 1 + d for d in rule["days"] or [first.day]}
        found = [date(y, m, d) for d in sorted(wanted) if 1 <= d <= size]
        return [d for d in found if not rule["weekdays"] or any(w == d.weekday() for _, w in rule["weekdays"])]
    found = set()
    for n, w in rule["weekdays"]:
        all_ = range(1 + (w - date(y, m, 1).weekday()) % 7, size + 1, 7)
        found.update(all_ if n == 0 else [all_[n - 1 if n > 0 else n]] if abs(n) <= len(all_) else [])
    return [date(y, m, d) for d in sorted(found)]


def words(rule: dict, first: date) -> str:
    """every day | every 2 weeks on Tue and Thu | every month on the 2nd Tue | every year, until Mar 1, 2027"""
    n = rule["interval"]
    text = f"every {rule['freq']}" if n == 1 else f"every {n} {rule['freq']}s"
    listed = [(f"the {_nth(k)} " if k else "") + calendar.day_abbr[w] for k, w in rule["weekdays"]]
    if rule["nth"] and listed:
        listed = [f"the {_nth(k)} of {_join(listed)}" if len(listed) > 1 else f"the {_nth(k)} {listed[0]}" for k in rule["nth"]]
    elif rule["days"]:
        listed = [f"the {_nth(d)}" + (" day" if d < 0 else "") for d in rule["days"]] + ([f"if it is a {' or '.join(listed)}"] if listed else [])
    if rule["freq"] == "week" and not listed:
        listed = [calendar.day_abbr[first.weekday()]]
    if listed:
        text += " on " + _join(listed)
    if rule["months"]:
        text += " in " + _join([calendar.month_abbr[m] for m in rule["months"]])
    if rule["until"]:
        d = date.fromisoformat(rule["until"])
        text += f", until {d:%b} {d.day}, {d.year}"
    return text


def _join(items: list[str]) -> str:
    return items[0] if len(items) == 1 else ", ".join(items[:-1]) + " and " + items[-1]


def _nth(n: int) -> str:
    if n < 0:
        return "last" if n == -1 else f"{_nth(-n)} last"
    return f"{n}" + ("th" if 10 <= n % 100 <= 20 else {1: "st", 2: "nd", 3: "rd"}.get(n % 10, "th"))
