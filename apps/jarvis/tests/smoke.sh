#!/bin/bash
# jarvis-app-smoke: start shelf-jarvis offscreen on a private bus with no daemon (its "isn't running" empty state),
# grab the window and fail on any QML warning. Temp XDG dirs: never touches the real ~/.config or ~/.local.
set -u
BIN=$1
T=$(mktemp -d "${TMPDIR:-/tmp}/jarvis-smoke-XXXXXX")
trap 'rm -rf "$T"' EXIT
export XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_CACHE_HOME="$T/cache" QT_FORCE_STDERR_LOGGING=1
export HOME="$T/home"
export SHELF_AGENT_CLAUDE=/nonexistent/claude   # never the developer's signed-in CLI (found through PATH)
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$HOME"
# a bus that starts nothing: on a PC with Shelf installed the usual one started the real daemon
conf=$(dirname "$(realpath "$0")")/../../../tools/dev/bare-bus.conf
dbus-run-session --config-file="$conf" -- timeout 40 "$BIN" --grab "$T/shot.png" > "$T/log" 2>&1
rc=$?
cat "$T/log"
[ $rc -eq 0 ] || { echo "FAIL: exit $rc"; exit 1; }
[ -s "$T/shot.png" ] || { echo "FAIL: no grab"; exit 1; }
if grep -E "TypeError|ReferenceError|Unable to assign|is not a type|qrc:.*(Error|error)|\.qml:[0-9]+" "$T/log"; then
    echo "FAIL: QML warnings"; exit 1
fi
echo "PASS"
