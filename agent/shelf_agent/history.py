"""Conversation history (IDEA.md 7.3/7.5): every conversation, kept locally for the Jarvis app's sidebar, search and
pins.

    ~/.local/share/shelf/agent/history.sqlite3
        conversations(id, title, kind, created, updated, pinned, tainted, messages, transcript, claude_session, local)

`messages` is the API history (what the next request sends); `transcript` is what the user saw, in order:
    {"type": "user", "text", "files": [...]}      {"type": "assistant", "text"}
    {"type": "request", "requestId", "tool", "command", "detail", "state": pending|allowed|denied|expired}
    {"type": "notice", "kind", "text", "undoId"}  {"type": "error", "text"}
    {"type": "card", "id", "kind": weather|windows|reminders|events|notes|files|setting, "data"}   (tools.py)
`claude_session` is the Claude Code session id of a conversation run on the Claude account (claude_cli.py); the next
Ask resumes it with --resume.
Retention: agent.json "historyDays" (0 = keep everything); pinned conversations are never pruned.
"""
import json
import sqlite3
import time
from pathlib import Path

SCHEMA = """
CREATE TABLE IF NOT EXISTS conversations (
    id TEXT PRIMARY KEY,
    title TEXT NOT NULL DEFAULT '',
    kind TEXT NOT NULL DEFAULT 'chat',
    created REAL NOT NULL,
    updated REAL NOT NULL,
    pinned INTEGER NOT NULL DEFAULT 0,
    tainted INTEGER NOT NULL DEFAULT 0,
    messages TEXT NOT NULL DEFAULT '[]',
    transcript TEXT NOT NULL DEFAULT '[]'
);
CREATE INDEX IF NOT EXISTS conversations_updated ON conversations(updated);
"""


class HistoryStore:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(self.path), isolation_level=None, check_same_thread=False)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=NORMAL")   # saving a turn doesn't wait for the disk (ledger.py)
        self.db.executescript(SCHEMA)
        cols = {row[1] for row in self.db.execute("PRAGMA table_info(conversations)")}
        if "claude_session" not in cols:   # added with Claude account mode
            self.db.execute("ALTER TABLE conversations ADD COLUMN claude_session TEXT NOT NULL DEFAULT ''")
        if "local" not in cols:            # a model on this computer took part: never sent to Claude (engine.py)
            self.db.execute("ALTER TABLE conversations ADD COLUMN local INTEGER NOT NULL DEFAULT 0")

    def close(self):
        self.db.close()

    def save(self, conv) -> None:
        self.db.execute(
            "INSERT INTO conversations(id, title, kind, created, updated, pinned, tainted, messages, transcript, "
            "claude_session, local) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(id) DO UPDATE SET title=excluded.title, "
            "kind=excluded.kind, updated=excluded.updated, pinned=excluded.pinned, tainted=excluded.tainted, "
            "messages=excluded.messages, transcript=excluded.transcript, claude_session=excluded.claude_session, "
            "local=excluded.local",
            (conv.id, conv.title, conv.kind, conv.created, conv.updated, int(conv.pinned), int(conv.tainted),
             json.dumps(conv.saved_messages()), json.dumps(conv.transcript), getattr(conv, "claude_session", "") or "",
             int(getattr(conv, "local", False))))

    def load(self, cid: str) -> dict | None:
        r = self.db.execute("SELECT id, title, kind, created, updated, pinned, tainted, messages, transcript, "
                            "claude_session, local FROM conversations WHERE id = ?", (cid,)).fetchone()
        if not r:
            return None
        return {"id": r[0], "title": r[1], "kind": r[2], "created": r[3], "updated": r[4], "pinned": bool(r[5]),
                "tainted": bool(r[6]), "messages": json.loads(r[7] or "[]"), "transcript": json.loads(r[8] or "[]"),
                "claude_session": r[9] or "", "local": bool(r[10])}

    def list(self, query: str = "", limit: int = 500) -> list[dict]:
        rows = self.db.execute("SELECT id, title, kind, created, updated, pinned, tainted, transcript FROM conversations "
                               "ORDER BY pinned DESC, updated DESC LIMIT ?", (limit,)).fetchall()
        words = [w for w in query.lower().split() if w]
        out = []
        for r in rows:
            transcript = json.loads(r[7] or "[]")
            texts = [t.get("text", "") for t in transcript if t.get("type") in ("user", "assistant")]
            snippet = ""
            if words:
                hay = (r[1] + "\n" + "\n".join(texts)).lower()
                if not all(w in hay for w in words):
                    continue
                for t in texts:   # the first line that mentions the query
                    if words[0] in t.lower():
                        i = t.lower().index(words[0])
                        snippet = ("…" if i > 40 else "") + t[max(0, i - 40):i + 80].replace("\n", " ")
                        break
            if not snippet:
                last = next((t for t in reversed(texts) if t.strip()), "")
                snippet = last[:120].replace("\n", " ")
            out.append({"id": r[0], "title": r[1], "kind": r[2], "created": r[3], "updated": r[4], "pinned": bool(r[5]),
                        "tainted": bool(r[6]), "snippet": snippet})
        return out

    def set_pinned(self, cid: str, pinned: bool) -> bool:
        return self.db.execute("UPDATE conversations SET pinned = ? WHERE id = ?", (int(pinned), cid)).rowcount > 0

    def rename(self, cid: str, title: str) -> bool:
        return self.db.execute("UPDATE conversations SET title = ? WHERE id = ?", (title[:120], cid)).rowcount > 0

    def delete(self, cid: str) -> bool:
        return self.db.execute("DELETE FROM conversations WHERE id = ?", (cid,)).rowcount > 0

    def prune(self, days: float) -> int:
        if not days or days <= 0:
            return 0
        cutoff = time.time() - days * 86400
        return self.db.execute("DELETE FROM conversations WHERE pinned = 0 AND updated < ?", (cutoff,)).rowcount
