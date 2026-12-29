#!/bin/bash
# SHOT_PRE_CMD helper for Settings > Jarvis screenshots (with SHELL_WRAP=tools/dev/jarvis-wrap.sh): seeds memories in
# the scenario's daemon data dir and connects the MCP servers from JARVIS_AGENT_JSON, so the pane shows real rows.
# Settings must read the same data dir: SHOT_SETTINGS_ENV="XDG_DATA_HOME=<OUT>/runtime/agent-data".
set -u
DB="${XDG_RUNTIME_DIR:?}/agent-data/shelf/agent/memory.sqlite3"
for _ in $(seq 50); do [ -f "$DB" ] && break; sleep 0.1; done
python3 - "$DB" <<'EOF'
import sqlite3, sys, time
db = sqlite3.connect(sys.argv[1])
now = time.time()
for i, t in enumerate(["The user's 5K PB is 19:40 (Nov 2026).", "Tempo runs are on Tuesdays at 6:15 AM.",
                       "The user prefers kilometres over miles."]):
    db.execute("INSERT INTO memories(text, created, conversation) VALUES (?, ?, '')", (t, now - (3 - i) * 86400))
db.commit()
EOF
gdbus call --session --dest org.shelf.Agent1 --object-path /org/shelf/Agent1 --method org.shelf.Agent1.ReloadMcp > /dev/null
