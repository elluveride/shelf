#!/bin/bash
# phone-qml-smoke: both windows offscreen on a private bus, without a service and with Phone switched off; fails on any QML warning
set -u
BIN=$1
T=$(mktemp -d "${TMPDIR:-/tmp}/phone-smoke-XXXXXX"); trap 'rm -rf "$T"' EXIT
export HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_CACHE_HOME="$T/cache" XDG_RUNTIME_DIR="$T/run" QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
mkdir -p "$HOME" "$XDG_CONFIG_HOME/shelf" "$XDG_DATA_HOME"; mkdir -m 700 "$XDG_RUNTIME_DIR"
conf=$(dirname "$(realpath "$0")")/../../../tools/dev/bare-bus.conf
rc=0
for mode in light dark; do
    printf '[Appearance]\nmode=%s\n' $mode > "$XDG_CONFIG_HOME/shelf/shell.conf"
    for args in "" "--messages" "--screen" "--camera"; do
        dbus-run-session --config-file="$conf" -- timeout 40 "$BIN" $args --grab "$T/shot.png" > "$T/log" 2>&1 || { echo "FAIL: $mode $args exit $?"; rc=1; }
        [ -s "$T/shot.png" ] || { echo "FAIL: $mode $args no picture"; rc=1; }
        grep -E "TypeError|ReferenceError|Unable to assign|is not a type|qrc:.*(Error|error)|\.qml:[0-9]+" "$T/log" && { echo "FAIL: QML warnings ($mode $args)"; rc=1; }
        rm -f "$T/shot.png"
    done
done
[ -e "$XDG_CONFIG_HOME/shelf/phone-on" ] && { echo "FAIL: looking at it switched Phone on"; rc=1; }
# as on a real desktop, without the tests' own variable: the service looks at /proc/<pid>/exe to know its app, and a crash leaves no dump
env -u SHELF_CRASH_TAG dbus-run-session --config-file="$conf" -- bash -c '"$1" > /dev/null 2>&1 & p=$!; sleep 3
    readlink "/proc/$p/exe" > /dev/null && grep -qE "^Max core file size +([01]) +[01] " "/proc/$p/limits"; r=$?; kill $p; exit $r' _ "$BIN" \
    || { echo "FAIL: the service can't see which program this is, or a crash would be dumped"; rc=1; }
[ $rc = 0 ] && echo PASS
exit $rc
