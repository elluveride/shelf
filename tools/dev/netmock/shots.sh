#!/bin/bash
# Screenshots of Shelf's networking UI in the nested harness, against the mocks on private buses only.
#   shots.sh <build> <out> <kwin-shot scenario>...      e.g. shots.sh build ~/.cache/x dark-cc:wifi light-settings:bluetooth
# SHOT_* variables are kwin-shot.sh's; NETMOCK_BLUEZ=off = bluetooth.service stopped, NETMOCK_BLUEZ=no-adapter;
# NETMOCK_AGENT=1 also runs the built shelf-net-agent inside each scenario (its alerts then appear like in a session).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
if [ -z "${NETMOCK_PRIVATE_SYSTEM_BUS:-}" ]; then exec "$here/private-system-bus.sh" "$0" "$@"; fi
build=$(realpath "$1"); out=$2; shift 2
export NETMOCK_STATE="$NETMOCK_TMP/state" SHELF_BLUETOOTH_SYSFS="$NETMOCK_TMP/sysfs" PATH="$here/bin:$PATH"
mkdir -p "$NETMOCK_STATE" "$SHELF_BLUETOOTH_SYSFS"
pids=()
trap 'kill "${pids[@]}" 2>/dev/null || true' EXIT
python3 "$here/mock-nm.py" --ready "$NETMOCK_TMP/nm.ready" & pids+=($!)
if [ "${NETMOCK_BLUEZ:-on}" != off ]; then
    [ "${NETMOCK_BLUEZ:-on}" = no-adapter ] || mkdir -p "$SHELF_BLUETOOTH_SYSFS/hci0"
    python3 "$here/mock-bluez.py" --ready "$NETMOCK_TMP/bluez.ready" $([ "${NETMOCK_BLUEZ:-on}" = no-adapter ] && echo --no-adapter) & pids+=($!)
else
    touch "$NETMOCK_TMP/bluez.ready"
fi
for _ in $(seq 50); do [ -e "$NETMOCK_TMP/nm.ready" ] && [ -e "$NETMOCK_TMP/bluez.ready" ] && break; sleep 0.1; done
if [ -n "${NETMOCK_AGENT:-}" ]; then
    export SHOT_PRE_CMD="QT_FORCE_STDERR_LOGGING=1 '$build/bin/shelf-net-agent' --no-kpasswd"
fi
bash "$here/../kwin-shot.sh" "$build" "$out" "$@"
