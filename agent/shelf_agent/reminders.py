"""Reminders: a list the user keeps with Jarvis, each with an optional time at which a notification comes.

    ~/.local/share/shelf/agent/reminders.sqlite3     reminders(id, text, due, created, done, told)

`due`, `created`, `done` and `told` are Unix times. One that came due while the computer was off or asleep is told as soon as Jarvis
runs again. The clock is looked at again every few minutes while something is due, so a changed clock or time zone doesn't matter.
"""
import asyncio
import sqlite3
import time
from datetime import datetime
from pathlib import Path

LOOK_AGAIN = 300
TEXT_LIMIT = 200


class ReminderStore:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(self.path), isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("CREATE TABLE IF NOT EXISTS reminders (id INTEGER PRIMARY KEY AUTOINCREMENT, text TEXT NOT NULL, due REAL, "
                        "created REAL NOT NULL, done REAL, told REAL)")

    def close(self):
        self.db.close()

    @staticmethod
    def _row(r) -> dict:
        return dict(zip(("id", "text", "due", "created", "done", "told"), r))

    def _select(self, where: str, *args) -> list[dict]:
        return [self._row(r) for r in self.db.execute(f"SELECT id, text, due, created, done, told FROM reminders WHERE {where}", args)]

    def add(self, text: str, due: float | None) -> int:
        return self.db.execute("INSERT INTO reminders(text, due, created) VALUES (?, ?, ?)", (text, due, time.time())).lastrowid

    def get(self, rid: int) -> dict | None:
        return next(iter(self._select("id = ?", rid)), None)

    def list(self, done: bool = False, limit: int = 100) -> list[dict]:
        """Open ones by time, those without one last; done ones, the latest first."""
        return self._select("done IS NOT NULL ORDER BY done DESC LIMIT ?" if done else "done IS NULL ORDER BY due IS NULL, due, id LIMIT ?", limit)

    def set_done(self, rid: int, done: bool) -> bool:
        return self.db.execute("UPDATE reminders SET done = ? WHERE id = ?", (time.time() if done else None, rid)).rowcount > 0

    def set_told(self, rid: int):
        self.db.execute("UPDATE reminders SET told = ? WHERE id = ?", (time.time(), rid))

    def delete(self, rid: int) -> bool:
        return self.db.execute("DELETE FROM reminders WHERE id = ?", (rid,)).rowcount > 0

    def waiting(self) -> list[dict]:
        return self._select("done IS NULL AND told IS NULL AND due IS NOT NULL ORDER BY due")


class Watch:
    """The clock beside a list of things to tell, reminders or events' alerts. Until start() (the daemon's, on its event loop) nothing
    rings. A subclass says what is `waiting` ({"id", "due", ...}) and how it is told; only what was told is `settled`."""
    REST: float | None = None     # look again after so long even when nothing is due

    def __init__(self, executor):
        self.executor = executor
        self._changed: asyncio.Event | None = None
        self._task: asyncio.Task | None = None
        self._telling: dict[int, asyncio.Task] = {}

    def waiting(self) -> list[dict]:
        raise NotImplementedError

    def message(self, r: dict) -> tuple[str, str, str]:
        """title, text, and what a click opens (Executor.notify)"""
        raise NotImplementedError

    def settled(self, r: dict):
        raise NotImplementedError

    def start(self):
        self._changed = asyncio.Event()
        self._task = asyncio.ensure_future(self._watch())

    def close(self):
        if self._task is not None and not self._task.done():
            try:
                self._task.cancel()
            except RuntimeError:   # its loop is gone already
                pass

    def changed(self):
        if self._changed is not None:
            self._changed.set()

    async def _watch(self):
        from .tools import wait_through_sleep
        while True:
            self._changed.clear()
            time.tzset()      # the time zone may be another one by now
            waiting = [r for r in self.waiting() if r["id"] not in self._telling]
            now = time.time()
            for r in waiting:
                if r["due"] <= now:
                    self._telling[r["id"]] = asyncio.ensure_future(self._tell(r))
            later = [r["due"] - now for r in waiting if r["due"] > now]
            waits = [asyncio.ensure_future(self._changed.wait())]
            if later or self._telling:   # one that couldn't be told (no notification server yet) is tried again
                waits.append(asyncio.ensure_future(wait_through_sleep(min([LOOK_AGAIN, *later]))))
            elif self.REST:
                waits.append(asyncio.ensure_future(wait_through_sleep(self.REST)))
            try:
                await asyncio.wait(waits, return_when=asyncio.FIRST_COMPLETED)
            finally:
                for w in waits:
                    w.cancel()

    async def _tell(self, r: dict):
        try:
            res = await self.executor.notify(*self.message(r))
            if res.ok or res.code == 124:
                self.settled(r)
        finally:
            self._telling.pop(r["id"], None)


class Reminders(Watch):
    def __init__(self, path: Path, executor):
        super().__init__(executor)
        self.store = ReminderStore(path)

    def close(self):
        super().close()
        self.store.close()

    def waiting(self):
        return self.store.waiting()

    def message(self, r):
        late = time.time() - r["due"] > 120
        return "Reminder", r["text"] + (f" (it was due {when(r['due'])})" if late else ""), "app"     # there is no page of reminders

    def settled(self, r):
        self.store.set_told(r["id"])


def parse_due(text) -> float | None:
    """ISO 8601 as the model writes it ("2026-12-28T09:00"), in the computer's time zone unless it names one."""
    s = str(text or "").strip()
    if not s:
        return None
    d = datetime.fromisoformat(s)
    if len(s) <= 10:   # a day alone: nine in the morning
        d = d.replace(hour=9)
    return d.timestamp()


def when(due: float | None) -> str:
    if due is None:
        return ""
    d, today = datetime.fromtimestamp(due), datetime.now()
    days = (d.date() - today.date()).days
    day = {0: "today", 1: "tomorrow", -1: "yesterday"}.get(days) or (f"{d:%A}" if 1 < days < 7 else f"{d:%b} {d.day}" + (f", {d.year}" if d.year != today.year else ""))
    return f"{day} at {d:%H:%M}"
