#!/usr/bin/env bash
# shelf-shell is single-instance for its surfaces (run inside a private bus: dbus-run-session -- single-instance.sh BIN)
#   1. a second shell exits at once with a message while another owns org.shelf.Shell
#   2. --replace asks the running one to quit (org.shelf.Shell.Quit) and takes the name over
#   3. --replace gets rid of a running one that hangs (the session's own shell starts with --replace)
#   4. --windowed --grab dev runs still work next to the owner (CTest qml-smoke, visual grabs)
set -u
bin=${1:?usage: single-instance.sh <shelf-shell> [first-shell binary, e.g. an older build without Quit]}
first=${2:-$bin}
[ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ] || { echo "needs a (private) session bus"; exit 2; }
work=$(mktemp -d)
a=; c=; d=
trap 'kill -9 $a $c $d 2>/dev/null; rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" XDG_DATA_HOME="$work/home/.local/share" \
  XDG_CACHE_HOME="$work/home/.cache" SHELF_NO_SYSTEM_APPEARANCE=1
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$work/run"; chmod 700 "$work/run"
export XDG_RUNTIME_DIR="$work/run"   # nothing here may reach the real session (compositor, runtime markers)
unset WAYLAND_DISPLAY DISPLAY
owner() { gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
  --method org.freedesktop.DBus.GetConnectionUnixProcessID org.shelf.Shell 2>/dev/null | sed -nE 's/^\(uint32 ([0-9]+),\)$/\1/p'; }
wait_owner() { for _ in $(seq 100); do o=$(owner); [ "$o" = "$1" ] && return 0; sleep 0.1; done; return 1; }
fail() { echo "FAIL: $*"; exit 1; }

"$first" >"$work/a.log" 2>&1 & a=$!
wait_owner $a || fail "first shell never owned org.shelf.Shell"
echo "ok: first shell (pid $a) owns org.shelf.Shell"

timeout 20 "$bin" >"$work/b.log" 2>&1; rc=$?
[ $rc -eq 0 ] || fail "second shell exit $rc (want 0)"
grep -q "already owns org.shelf.Shell" "$work/b.log" || { cat "$work/b.log"; fail "no message from second shell"; }
[ "$(owner)" = "$a" ] || fail "owner changed"
kill -0 $a || fail "first shell died"
echo "ok: second shell stepped aside: $(grep -o 'another shell.*' "$work/b.log" | head -1)"

timeout 60 "$bin" --windowed --demo --grab "$work/grab" >"$work/g.log" 2>&1; rc=$?
[ $rc -eq 0 ] || { tail "$work/g.log"; fail "--windowed --grab next to the owner: exit $rc"; }
ls "$work/grab"/*.png >/dev/null 2>&1 || fail "--grab saved nothing"
[ "$(owner)" = "$a" ] || fail "--grab run took the name"
echo "ok: --windowed --grab run next to the owner ($(ls "$work/grab" | wc -l) surfaces)"

"$bin" --replace >"$work/c.log" 2>&1 & c=$!
wait_owner $c || { cat "$work/c.log"; fail "--replace never took the name"; }
for _ in $(seq 50); do kill -0 $a 2>/dev/null || break; sleep 0.1; done
kill -0 $a 2>/dev/null && fail "old shell still running after --replace"
wait $a; rc=$?
# 0 after Quit; 143 (SIGTERM, a clean exit for systemd's Restart=on-failure) for a first shell without Quit
[ $rc -eq 0 ] || [ $rc -eq 143 ] || fail "old shell exit $rc after --replace (want 0/143, so Restart=on-failure leaves it)"
echo "ok: --replace: pid $c took over, old shell exited 0"

kill -STOP $c
"$bin" --replace >"$work/d.log" 2>&1 & d=$!
wait_owner $d || wait_owner $d || { cat "$work/d.log"; fail "--replace never got past a shell that hangs"; }
echo "ok: --replace: pid $d took over from a shell that hangs"
exit 0
