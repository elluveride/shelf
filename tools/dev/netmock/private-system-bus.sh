#!/bin/bash
# Run a command with a PRIVATE stand-in for the system bus (DBUS_SYSTEM_BUS_ADDRESS) and a private session bus,
# so Shelf's networking code and agents talk to the python mocks in this directory and never to the owner's real
# NetworkManager / bluetoothd / kiod. Exported before dbus-run-session so D-Bus-activated helpers see it too.
#   private-system-bus.sh <command> [args...]
# The command can find the mocks in $NETMOCK_DIR and starts them itself (see mock-nm.py / mock-bluez.py).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/netmock.XXXXXX")
cleanup() { [ -n "${bus_pid:-}" ] && kill "$bus_pid" 2>/dev/null; rm -rf "$tmp"; }
trap cleanup EXIT
dbus-daemon --session --nofork --address="unix:path=$tmp/system_bus" --print-address=3 3>"$tmp/addr" &
bus_pid=$!
for _ in $(seq 50); do [ -s "$tmp/addr" ] && break; sleep 0.1; done
addr=$(head -1 "$tmp/addr")
case "$addr" in
    ""|*/run/dbus/system_bus_socket*|*/var/run/dbus/*) echo "private-system-bus: no private bus" >&2; exit 2 ;;
esac
export DBUS_SYSTEM_BUS_ADDRESS="$addr"
export NETMOCK_PRIVATE_SYSTEM_BUS="$addr"   # tests assert the system bus they use is this one
export NETMOCK_DIR="${NETMOCK_DIR:-$here}"
export NETMOCK_TMP="$tmp"
"$here/../test-bus.sh" "$@"
