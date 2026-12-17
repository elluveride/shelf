#!/bin/sh
# Loads every Open/Save panel kind offscreen and fails on QML runtime errors (the panel QML and the Finder views it
# hosts). Usage: qml-smoke.sh <xdg-desktop-portal-shelf>
bin="$1"
[ -x "$bin" ] || { echo "no binary: $bin"; exit 1; }
fail=0
dir=$(mktemp -d)
mkdir -p "$dir/Documents" "$dir/folder" && touch "$dir/a.png" "$dir/b.txt" "$dir/c.jpg"
for kind in open open-multiple open-folder save save-files; do
    for mode in "" --collapsed; do
        [ -n "$mode" ] && [ "$kind" != save ] && continue
        log="$dir/$kind$mode.log"
        QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1 \
            timeout 6 "$bin" --demo "$kind" --folder "$dir" $mode >"$log" 2>&1
        code=$?
        # timeout (124) is the expected end: the panel waits for a click
        if [ $code -ne 124 ] && [ $code -ne 0 ]; then
            echo "FAIL $kind$mode: exit $code"; cat "$log"; fail=1
        fi
        if grep -E 'TypeError|ReferenceError|Unable to assign|is not a type|qrc:.*(Error|error)|file:.*qml:[0-9]+' "$log" | grep -v 'kf.windowsystem' ; then
            echo "FAIL $kind$mode: QML errors"; fail=1
        else
            echo "ok $kind$mode"
        fi
    done
done
rm -rf "$dir"
exit $fail
