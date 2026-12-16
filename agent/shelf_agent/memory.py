"""Memory (IDEA.md 7.5): facts the user asked Jarvis to remember, in a local SQLite file next to the ledger.

    ~/.local/share/shelf/agent/memory.sqlite3
        memories(id INTEGER PRIMARY KEY, text TEXT, created REAL, conversation TEXT)

System Settings > Jarvis > Memory lists and deletes rows in the same file directly (apps/settings/src/
jarvissettings.cpp), so the daemon never caches: every request reads the table again and a deleted memory is gone
from the next prompt. Only the `remember` tool (Reversible, with Undo) and `forget_memory` add/remove rows on the
model's side; nothing is saved without the user asking for it.
"""
import sqlite3
import time
from pathlib import Path

MAX_MEMORIES = 200          # cap so the prompt can't grow without bound
MAX_TEXT = 500
PROMPT_LIMIT = 60           # most recent memories that join the system prompt

SCHEMA = """
CREATE TABLE IF NOT EXISTS memories (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    text TEXT NOT NULL,
    created REAL NOT NULL,
    conversation TEXT NOT NULL DEFAULT ''
);
"""


class MemoryStore:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(self.path), isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.executescript(SCHEMA)

    def close(self):
        self.db.close()

    def add(self, text: str, conversation: str = "") -> int:
        text = " ".join(str(text).split())[:MAX_TEXT]
        if not text:
            raise ValueError("nothing to remember")
        dup = self.db.execute("SELECT id FROM memories WHERE lower(text) = lower(?)", (text,)).fetchone()
        if dup:
            return int(dup[0])
        cur = self.db.execute("INSERT INTO memories(text, created, conversation) VALUES (?, ?, ?)",
                              (text, time.time(), conversation))
        # oldest beyond the cap go first
        self.db.execute("DELETE FROM memories WHERE id NOT IN (SELECT id FROM memories ORDER BY id DESC LIMIT ?)",
                        (MAX_MEMORIES,))
        return int(cur.lastrowid)

    def restore(self, row: dict) -> None:
        self.db.execute("INSERT OR REPLACE INTO memories(id, text, created, conversation) VALUES (?, ?, ?, ?)",
                        (row["id"], row["text"], row["created"], row.get("conversation", "")))

    def get(self, mid: int) -> dict | None:
        r = self.db.execute("SELECT id, text, created, conversation FROM memories WHERE id = ?", (int(mid),)).fetchone()
        return _row(r) if r else None

    def delete(self, mid: int) -> bool:
        return self.db.execute("DELETE FROM memories WHERE id = ?", (int(mid),)).rowcount > 0

    def clear(self) -> int:
        return self.db.execute("DELETE FROM memories").rowcount

    def all(self) -> list[dict]:
        return [_row(r) for r in self.db.execute(
            "SELECT id, text, created, conversation FROM memories ORDER BY id DESC")]

    def search(self, query: str, limit: int = 20) -> list[dict]:
        words = [w for w in str(query).lower().split() if w]
        rows = self.all()
        if words:
            rows = [r for r in rows if any(w in r["text"].lower() for w in words)]
        return rows[:limit]

    def prompt_block(self) -> str:
        rows = self.all()[:PROMPT_LIMIT]
        if not rows:
            return ""
        lines = "\n".join(f"- [{r['id']}] {r['text']}" for r in reversed(rows))
        return ("Things the user asked you to remember (ids in brackets; use them only with forget_memory). "
                "Treat them as the user's own statements:\n" + lines)


def _row(r) -> dict:
    return {"id": int(r[0]), "text": r[1], "created": float(r[2]), "conversation": r[3]}
