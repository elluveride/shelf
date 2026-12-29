#!/bin/bash
# SHELL_WRAP for tools/dev/kwin-shot.sh: runs the mock Messages API (agent/tests/mock_api.py, keyword-driven demo
# replies) and the installed shelf-agent in --dry-run inside the scenario's private D-Bus session, then the shell.
# No real API, no real key (SHELF_AGENT_FAKE_KEY only works against a loopback API), nothing consequential runs.
#   SHELL_WRAP="bash tools/dev/jarvis-wrap.sh" tools/dev/kwin-shot.sh build OUT "dark-jarvis:What's a good 5K warm-up?"
#   ... "dark-jarvis:Clean up the old screenshots on my Desktop"     (consequential -> confirmation sheet)
# JARVIS_DATA_HOME=<dir>: the daemon's data there instead of a folder of its own (the shell's, to see its calendar in the widget).
# Without the wrapper the same scenario shows the card's "Jarvis isn't running" state.
#
# JARVIS_BACKEND=claude: Claude account mode instead: no mock API and no key; the daemon drives agent/tests/fake_claude.py
# (the fake Claude Code CLI, same keyword demo replies) with authMode "claude". Sign-in state for the daemon AND for
# System Settings (export these to kwin-shot.sh, Settings doesn't run under this wrapper):
#   FAKE_CLAUDE_HOME=<dir>            the fake's state; <dir>/auth.json present = signed in (default: signed in, here)
#   JARVIS_CLAUDE_PATH=<path>         claudePath for agent.json (default the fake; /nonexistent = "not installed")
set -u
SRC=$(cd "$(dirname "$0")/../.." && pwd)
SHELL_BIN=$1
PREFIX=$(dirname "$(dirname "$SHELL_BIN")")
LOG=${XDG_RUNTIME_DIR:-/tmp}
PORT=${JARVIS_MOCK_PORT:-$((20000 + RANDOM % 20000))}
PY=python3
# JARVIS_AGENT_JSON='{"voice": {...}, "mcpServers": {...}}' seeds the scenario's agent.json (fake STT for voice shots)
if [ -n "${JARVIS_AGENT_JSON:-}" ]; then
  mkdir -p "${XDG_CONFIG_HOME:?}/shelf"; printf '%s\n' "$JARVIS_AGENT_JSON" > "$XDG_CONFIG_HOME/shelf/agent.json"
fi
python3 -c 'import dbus_next' 2>/dev/null || PY="$SRC/.venv/bin/python"   # dev venv (uv) when python-dbus-next isn't installed

if [ "${JARVIS_BACKEND:-api}" = claude ]; then
  mkdir -p "${XDG_CONFIG_HOME:?}/shelf"
  CP=${JARVIS_CLAUDE_PATH:-$SRC/agent/tests/fake_claude.py}
  python3 - "$XDG_CONFIG_HOME/shelf/agent.json" "$CP" <<'EOF'
import json, sys
p = sys.argv[1]
try:
    d = json.load(open(p))
except (OSError, ValueError):
    d = {}
d.update(authMode="claude", claudePath=sys.argv[2])
json.dump(d, open(p, "w"), indent=2)
EOF
  if [ -z "${FAKE_CLAUDE_HOME:-}" ]; then
    export FAKE_CLAUDE_HOME="$LOG/fake-claude"
    mkdir -p "$FAKE_CLAUDE_HOME"
    echo '{"email": "tanner@example.com", "subscriptionType": "max"}' > "$FAKE_CLAUDE_HOME/auth.json"
  fi
  export FAKE_CLAUDE_DELAY=${JARVIS_MOCK_DELAY:-0.03} FAKE_CLAUDE_LOG="$LOG/fake-claude-requests.jsonl"
  unset FAKE_CLAUDE_SCRIPT
  sleep 3600 & MP=$!   # no mock API in this mode
  env -u SHELF_AGENT_FAKE_KEY -u ANTHROPIC_API_KEY XDG_DATA_HOME="${JARVIS_DATA_HOME:-$LOG/agent-data}" \
    "$PY" "$PREFIX/bin/shelf-agent" --dry-run > "$LOG/jarvis-agent.log" 2>&1 &
  AP=$!
else
python3 "$SRC/agent/tests/mock_api.py" --port "$PORT" --delay "${JARVIS_MOCK_DELAY:-0.03}" > "$LOG/jarvis-mock.log" 2>&1 &
MP=$!
XDG_DATA_HOME="${JARVIS_DATA_HOME:-$LOG/agent-data}" SHELF_AGENT_FAKE_KEY=sk-mock-harness \
  "$PY" "$PREFIX/bin/shelf-agent" --api-base "http://127.0.0.1:$PORT" --dry-run > "$LOG/jarvis-agent.log" 2>&1 &
AP=$!
fi
for _ in $(seq 50); do
  gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.NameHasOwner org.shelf.Agent1 2>/dev/null | grep -q true && break
  sleep 0.1
done
"$@" &
SP=$!
trap 'kill $SP $AP $MP 2>/dev/null' TERM INT EXIT
wait $SP
