#!/bin/bash
# tools/dev/try.sh as somebody uses it, on a nested desktop: the window comes, Shelf is in it, what is in there can't change files outside
# or reach a system bus, and closing the window ends everything.   tools/dev/try-e2e.sh <build-dir> <out-dir>   ends in RESULT ok
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
if [ -z "${TRY_INNER:-}" ]; then
  build=$(realpath "$1") out=$(realpath -m "$2")
  mkdir -p "$out"
  export TRY_INNER=1 TRY_BUILD=$build TRY_OUT=$out
  SHOT_W=1700 SHOT_H=1050 SHOT_APP_EXITS=1 SHOT_APP_WAIT=180 SHOT_APP_CMD="$here/try-e2e.sh" "$here/kwin-shot.sh" "$build" "$out/outer" dark-run-try > "$out/outer.log" 2>&1
  cat "$out/outer/run-dark-run-try.log"
  grep -q '^RESULT ok' "$out/outer/run-dark-run-try.log"; exit
fi
bad=0
check() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; bad=1; fi; }
unset SHOT_W SHOT_H SHOT_APP_CMD SHOT_APP_WAIT SHOT_APP_EXITS SHOT_PREFIX
export TMPDIR=$TRY_OUT/tmp; rm -rf "$TMPDIR"; mkdir -p "$TMPDIR"
"$here/try.sh" "$TRY_BUILD" --size 1280x800 > "$TRY_OUT/try.log" 2>&1 & try=$!
work=; for _ in $(seq 100); do work=$(ls -d "$TMPDIR"/shelf-try.*/out 2>/dev/null); [ -n "$work" ] && [ -S "$work/runtime/shot" ] && break; sleep 0.3; done
check "Shelf's compositor starts" '[ -S "$work/runtime/shot" ]'
sleep 9
python3 "$here/kwin-capture.py" "$TRY_OUT/window.png" > /dev/null
check "the shell runs in it" 'pgrep -f "$work/prefix/bin/shelf-shell" > /dev/null'
pid=$(pgrep -f "^$work/prefix/bin/shelf-shell" | head -1)
in_there() { nsenter --preserve-credentials -U -m -t "$pid" -- "$@"; }
check "nothing outside its folder can be written" '! in_there touch "$TRY_OUT/x" 2>/dev/null && [ ! -e "$TRY_OUT/x" ] && in_there touch "$work/x"'
check "no system bus" '! in_there ls /run/dbus/system_bus_socket 2>/dev/null'
check "no network" '[ "$(readlink /proc/"$pid"/ns/net)" != "$(readlink /proc/self/ns/net)" ]'
check "its home is its own" 'tr "\0" "\n" < /proc/"$pid"/environ | grep -qx "HOME=$work/home"'
"$here/kwin-js.sh" "$TRY_OUT/outer/kwin-dark-run-try.log" 'for (const w of workspace.windowList()) if (/KDE Wayland Compositor|KWin/.test(w.caption)) { print("its title: " + w.caption); w.closeWindow() }'
for _ in $(seq 60); do kill -0 $try 2>/dev/null || break; sleep 0.5; done
check "closing the window ends it" '! kill -0 $try 2>/dev/null'
wait $try; check "without an error" '[ $? = 0 ]'
check "nothing is left behind" '[ -z "$(ls -A "$TMPDIR")" ] && ! pgrep -f "$work" > /dev/null'
cat "$TRY_OUT/try.log"; [ $bad = 0 ] && echo "RESULT ok" || echo "RESULT failed"
