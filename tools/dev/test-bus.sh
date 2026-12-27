#!/bin/bash
# Run a command on a private session bus that starts only the services in test-bus-services/ (see test-bus.conf).
#   tools/dev/test-bus.sh <command> [args...]
# SHELF_TEST_BUS=all: every installed service, for a test of KDE's own ones (kwallet-pam.py). The command then has to hand them
# the nested display (dbus-update-activation-environment), as kwin-shot.sh does.
# No core files (they filled the disk with gigabytes of KDE's); SHELF_CORES=1 turns them on. If one of our own programs crashed
# it says so and exits with 99 (crashes.py); SHELF_CRASH_OK=1: a test that crashes one on purpose.
here=$(dirname "$(realpath "$0")")
[ "${SHELF_CORES:-0}" = 1 ] || ulimit -c 0
export SHELF_CRASH_TAG=$$-$(date +%s%N) SHELF_CRASH_SINCE=$(date +%s)
bus=(--config-file="$here/test-bus.conf")
[ "${SHELF_TEST_BUS:-}" = all ] && bus=()
dbus-run-session "${bus[@]}" -- "$@" <&0 &
child=$!
trap 'kill $child 2>/dev/null' TERM INT HUP
wait $child; rc=$?
while kill -0 $child 2>/dev/null; do wait $child; rc=$?; done   # a signal ends the first wait
[ "${SHELF_CRASH_OK:-0}" = 1 ] || python3 "$here/crashes.py" "$SHELF_CRASH_TAG" "$SHELF_CRASH_SINCE" || rc=99
exit $rc
