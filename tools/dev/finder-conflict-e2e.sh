#!/bin/bash
# Finder name-conflict alert end to end, inside a kwin-shot scenario (nested KWin, private bus and dirs):
# copies src/notes.txt (Cmd+C in a Finder window with it selected), opens dst/ (which already has a notes.txt) and
# pastes (Cmd+V); KIO's conflict then shows Finder's Golden Gate alert (qml/JobAlert.qml), not KDE's RenameDialog.
#   SHOT_APP_CMD="bash tools/dev/finder-conflict-e2e.sh <build>" SHOT_APP_WAIT=12 kwin-shot.sh <build> <out> dark-run-conflict
# FINDER_E2E_ITEMS=2 copies two conflicting items (adds Skip and Apply to All).
set -u
B=$(realpath "${1:-build}")
D=$(dirname "$XDG_RUNTIME_DIR")/conflict; rm -rf "$D"; mkdir -p "$D/Downloads" "$D/Projects"
echo new > "$D/Downloads/notes.txt"; echo old > "$D/Projects/notes.txt"
SEL=("$D/Downloads/notes.txt")
if [ "${FINDER_E2E_ITEMS:-1}" = 2 ]; then
  echo new > "$D/Downloads/todo.txt"; echo old > "$D/Projects/todo.txt"
fi
FI="$B/bin/shelf-fakeinput"
"$B/bin/shelf-finder" --select "$D/Downloads/notes.txt" > "$D/finder.log" 2>&1 &
sleep 3
if [ "${FINDER_E2E_ITEMS:-1}" = 2 ]; then "$FI" keydown 125 key 30 keyup 125; sleep 0.4; fi   # Cmd+A
"$FI" keydown 125 key 46 keyup 125; sleep 0.6    # Cmd+C
"$B/bin/shelf-finder" "$D/Projects" >> "$D/finder.log" 2>&1
sleep 2.5
"$FI" keydown 125 key 47 keyup 125               # Cmd+V
sleep 2
grep -E 'TypeError|ReferenceError|Unable to assign|JobAlert' "$D/finder.log"
wait
