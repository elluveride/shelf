#!/bin/bash
# The phone against the made-up one in a nested session, without the graphics card and on loopback only.
#   tools/dev/phone-e2e.sh <build> <out> [light|dark]...      (captures in <out>/shots, tools/dev/phone-e2e.py)
set -u
here=$(dirname "$(realpath "$0")"); build=$(realpath "$1"); out=$(realpath -m "$2"); shift 2
mkdir -p "$out/shots"
[ -x "$build/bin/shelf-fakeinput" ] || bash "$here/fakeinput/build.sh" "$build/bin/shelf-fakeinput" > /dev/null
export UIDRIVE_BUILD=$build UIDRIVE_OUT=$out/shots DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent GSETTINGS_BACKEND=memory SHELF_START_DIR=$out/start
export SHELF_PHONE_LISTEN=127.0.0.1 SHELF_PHONE_PORT=${SHELF_PHONE_PORT:-$(python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')}
export SHOT_WIDGETS='{"version":1,"widgets":[{"id":"b1","kind":"batteries","size":"medium","col":0,"row":0}]}'
rc=0
for mode in "${@:-light}"; do
    SHOT_APP_CMD="python3 $here/phone-e2e.py $mode" SHOT_APP_WAIT=420 SHOT_APP_EXITS=1 bwrap --dev-bind / / --tmpfs /dev/dri --die-with-parent "$here/kwin-shot.sh" "$build" "$out/$mode" "$mode-run-phone" > "$out/$mode.log" 2>&1
    cat "$out/$mode/run-$mode-run-phone.log"
    grep -hE "Error decoding|TypeError|ReferenceError" "$out/$mode"/shell-*.log | sort -u | grep . && { echo "FAIL the shell's log"; rc=1; }
    grep -q "RESULT ok" "$out/$mode/run-$mode-run-phone.log" || rc=1
done
exit $rc
