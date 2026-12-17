#!/bin/bash
# Run a KWin script snippet in the current session bus and print what it print()s.
#   tools/dev/kwin-js.sh KWIN_LOG 'print(workspace.windowList().length)'
# KWIN_LOG: the nested KWin's stderr log (kwin-shot.sh writes OUT/kwin-<scenario>.log and turns on
# kwin_scripting logging there). Lines come back without the "js: " prefix.
LOG=$1; CODE=$2
F=$(mktemp --suffix=.js "${TMPDIR:-/tmp}/kwinjs-XXXXXX")
TAG="kwinjs-$RANDOM$RANDOM"
printf 'print("%s-begin");\ntry {\n%s\n} catch (e) { print("ERROR " + e); }\nprint("%s-end");\n' "$TAG" "$CODE" "$TAG" > "$F"
ID=$(gdbus call --session --dest org.kde.KWin --object-path /Scripting --method org.kde.kwin.Scripting.loadScript "$F" "$TAG" | grep -o '[0-9]\+' | head -1)
gdbus call --session --dest org.kde.KWin --object-path "/Scripting/Script$ID" --method org.kde.kwin.Script.run >/dev/null
for i in $(seq 40); do grep -q "$TAG-end" "$LOG" 2>/dev/null && break; sleep 0.05; done
gdbus call --session --dest org.kde.KWin --object-path /Scripting --method org.kde.kwin.Scripting.unloadScript "$TAG" >/dev/null
rm -f "$F"
sed -n "/$TAG-begin/,/$TAG-end/p" "$LOG" | grep -v "$TAG-" | sed 's/^js: //'
