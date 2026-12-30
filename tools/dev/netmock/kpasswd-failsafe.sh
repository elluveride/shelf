#!/bin/bash
# Proves the kpasswdserver fail-safe on a private session bus with throw-away HOME/XDG dirs: while shelf-net-agent runs
# it owns org.kde.kpasswdserver6; once it is gone, the next KIO password call D-Bus-activates KDE's kiod6.
# Only asks "is anything cached?" (never opens a dialog, never sees a password).
#   kpasswd-failsafe.sh <build>
set -euo pipefail
build=$(realpath "$1")
if [ -z "${KPF_INNER:-}" ]; then
    work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
    mkdir -p "$work"/{home,config,data,cache}
    HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_CACHE_HOME="$work/cache" \
        QT_QPA_PLATFORM=offscreen KPF_INNER=1 "$(dirname "$0")/private-system-bus.sh" "$0" "$build"
    exit
fi
pid_of() {
    gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
          --method org.freedesktop.DBus.GetConnectionUnixProcessID "$1" 2>/dev/null | grep -oE '[0-9]+,' | tr -d , || true
}
owner() {
    local pid; pid=$(pid_of org.kde.kpasswdserver6)
    [ -n "$pid" ] && basename "$(readlink "/proc/$pid/exe")" || echo nobody
}
"$build/bin/shelf-net-agent" --no-nm --no-bluez & agent=$!
for _ in $(seq 50); do [ "$(owner)" = shelf-net-agent ] && break; sleep 0.1; done
"$build/bin/kpasswd-client" check smb://nas.local/x taylor >/dev/null
with=$(owner)
kill "$agent"; wait "$agent" 2>/dev/null || true
gone=$(owner)
timeout 30 "$build/bin/kpasswd-client" check smb://nas.local/x taylor >/dev/null || true
after=$(owner)
# whatever KDE services this private bus activated must not outlive it
for n in org.kde.kpasswdserver6 org.kde.kwalletd6 org.kde.secretservicecompat; do
    p=$(pid_of "$n"); [ -z "$p" ] || kill "$p" 2>/dev/null || true
done
echo "with the agent: $with; agent stopped: $gone; after the next KIO call: $after"
[ "$with" = shelf-net-agent ] && [ "$gone" = nobody ] && [ "$after" = kiod6 ]
