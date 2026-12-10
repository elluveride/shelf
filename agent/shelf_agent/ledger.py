"""Local token usage ledger (SQLite, ~/.local/share/shelf/agent/usage.sqlite3) and the monthly spend cap.

Every API response is recorded with its cost at the time (pricing.py), so a later price change doesn't rewrite
history. System Settings reads the same file (read-only) to show this month's usage.
"""
import sqlite3
import time
from datetime import datetime
from pathlib import Path

from . import pricing

SCHEMA = """
CREATE TABLE IF NOT EXISTS usage (
    id INTEGER PRIMARY KEY,
    ts REAL NOT NULL,
    month TEXT NOT NULL,
    model TEXT NOT NULL,
    conversation TEXT,
    input_tokens INTEGER NOT NULL DEFAULT 0,
    output_tokens INTEGER NOT NULL DEFAULT 0,
    cache_write_tokens INTEGER NOT NULL DEFAULT 0,
    cache_read_tokens INTEGER NOT NULL DEFAULT 0,
    web_searches INTEGER NOT NULL DEFAULT 0,
    cost_usd REAL NOT NULL
);
CREATE INDEX IF NOT EXISTS usage_month ON usage(month);
"""


def month_key(ts: float | None = None) -> str:
    return datetime.fromtimestamp(ts if ts is not None else time.time()).strftime("%Y-%m")


class Ledger:
    def __init__(self, path: Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(self.path)
        self.db.executescript(SCHEMA)
        self.db.commit()

    def record(self, model: str, usage: dict, conversation: str = "", ts: float | None = None) -> float:
        ts = time.time() if ts is None else ts
        inp = int(usage.get("input_tokens") or 0)
        out = int(usage.get("output_tokens") or 0)
        cw = int(usage.get("cache_creation_input_tokens") or 0)
        cr = int(usage.get("cache_read_input_tokens") or 0)
        ws = int((usage.get("server_tool_use") or {}).get("web_search_requests") or 0)
        cost = pricing.cost_usd(model, inp, out, cw, cr, ws)
        self.db.execute("INSERT INTO usage (ts, month, model, conversation, input_tokens, output_tokens,"
                        " cache_write_tokens, cache_read_tokens, web_searches, cost_usd) VALUES (?,?,?,?,?,?,?,?,?,?)",
                        (ts, month_key(ts), model, conversation, inp, out, cw, cr, ws, cost))
        self.db.commit()
        return cost

    def month(self, month: str | None = None) -> dict:
        month = month or month_key()
        row = self.db.execute("SELECT COUNT(*), COALESCE(SUM(input_tokens),0), COALESCE(SUM(output_tokens),0),"
                              " COALESCE(SUM(cache_write_tokens),0), COALESCE(SUM(cache_read_tokens),0),"
                              " COALESCE(SUM(cost_usd),0) FROM usage WHERE month = ?", (month,)).fetchone()
        return {"month": month, "requests": row[0], "input_tokens": row[1], "output_tokens": row[2],
                "cache_write_tokens": row[3], "cache_read_tokens": row[4], "cost_usd": round(row[5], 6)}

    def spent(self, month: str | None = None) -> float:
        return self.month(month)["cost_usd"]

    def over_cap(self, cap_usd: float, month: str | None = None) -> bool:
        return self.spent(month) >= cap_usd

    def close(self):
        self.db.close()
