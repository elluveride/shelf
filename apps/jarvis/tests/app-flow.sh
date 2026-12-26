#!/bin/bash
# jarvis-app-flow: the Jarvis app's UI against the real shelf-agent daemon (--dry-run) and the mock Messages API, on
# a private session bus with temp XDG dirs. Nothing real runs: the daemon only logs "[dry run] would run".
#   app-flow.sh <tst_jarvisapp> <python-with-dbus_next> <agent-dir>
set -u
TST=$1; PY=$2; AGENT=$3
T=$(mktemp -d "${TMPDIR:-/tmp}/jarvis-flow-XXXXXX")
trap 'rm -rf "$T"' EXIT
export T TST PY AGENT HOME="$T/home"; mkdir -p "$HOME"
export SHELF_AGENT_CLAUDE=/nonexistent/claude   # never the developer's signed-in CLI (found through PATH)
dbus-run-session --config-file="$(dirname "$(realpath "$0")")/../../../tools/dev/bare-bus.conf" -- bash -c '
  export XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_CACHE_HOME="$T/cache"
  mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
  PORT=$(python3 -c "import socket; s=socket.socket(); s.bind((\"127.0.0.1\",0)); print(s.getsockname()[1])")
  python3 "$AGENT/tests/mock_api.py" --port "$PORT" --delay 0.002 > "$T/mock.log" 2>&1 &
  MP=$!
  SHELF_AGENT_FAKE_KEY=sk-flow PYTHONPATH="$AGENT" PYTHONUNBUFFERED=1 \
    "$PY" -m shelf_agent --api-base "http://127.0.0.1:$PORT" --dry-run > "$T/agent.log" 2>&1 &
  AP=$!
  for _ in $(seq 100); do
    gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
      --method org.freedesktop.DBus.NameHasOwner org.shelf.Agent1 2>/dev/null | grep -q true && break
    sleep 0.05
  done
  echo "attached notes" > "$T/notes.txt"
  JARVIS_FLOW_LOG="$T/agent.log" JARVIS_FLOW_FILE="$T/notes.txt" QT_FORCE_STDERR_LOGGING=1 "$TST"
  rc=$?
  kill $AP $MP 2>/dev/null; wait $AP 2>/dev/null
  echo "--- daemon log ---"; cat "$T/agent.log"
  exit $rc
'
