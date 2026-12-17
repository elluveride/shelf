#!/bin/sh
# shelf-polkit-agent --demo offscreen: fails on QML runtime errors. Usage: qml-smoke.sh <shelf-polkit-agent>
bin="$1"; fail=0
for mode in "" --wrong; do
    log=$(mktemp)
    QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1 timeout 5 "$bin" --demo $mode >"$log" 2>&1
    code=$?
    if [ $code -ne 124 ] && [ $code -ne 0 ]; then echo "FAIL demo$mode: exit $code"; cat "$log"; fail=1; fi
    if grep -E 'TypeError|ReferenceError|Unable to assign|is not a type|qrc:.*:[0-9]+|file:.*qml:[0-9]+' "$log"; then
        echo "FAIL demo$mode: QML errors"; fail=1
    else
        echo "ok demo$mode"
    fi
    rm -f "$log"
done
exit $fail
