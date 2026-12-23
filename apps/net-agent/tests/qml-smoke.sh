#!/bin/sh
# shelf-net-agent --demo <kind> offscreen: every alert loads without QML runtime errors. Usage: qml-smoke.sh <shelf-net-agent>
bin="$1"; fail=0
for kind in wifi wifi-retry 8021x vpn bt-confirm bt-pin bt-display bt-authorize server server-error; do
    log=$(mktemp)
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1 timeout 3 "$bin" --demo "$kind" >"$log" 2>&1
    code=$?
    if [ $code -ne 124 ] && [ $code -ne 0 ]; then echo "FAIL $kind: exit $code"; cat "$log"; fail=1; fi
    if grep -E 'TypeError|ReferenceError|Unable to assign|is not a type|qrc:.*:[0-9]+|file:.*qml:[0-9]+' "$log"; then
        echo "FAIL $kind: QML errors"; fail=1
    else
        echo "ok $kind"
    fi
    rm -f "$log"
done
exit $fail
