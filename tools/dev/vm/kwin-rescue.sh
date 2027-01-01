#!/bin/bash
# A KWin that hangs, in a virtual machine: the kernel's line through /dev/kmsg and SIGSTOP, unlocked and locked (session/shelf-kwin-rescue).
#   kwin-rescue.sh IMAGE OUT      IMAGE: a used machine with Shelf (tester/tester). Pictures, journal and RESULT in OUT
HERE=$(cd "$(dirname "$0")" && pwd); V=$HERE/vm.py; SRC=$HERE/../../..; M=rescue; IMAGE=$1; O=$2; mkdir -p "$O"; R=$O/result.txt; : > "$R"
say() { echo "$*" | tee -a "$R"; }
die() { say "RESULT FAILED: $1"; "$V" stop $M; exit 1; }
inside() { timeout 30 "$V" run $M "$1" 2>/dev/null; }
bad=0
check() { if [ "$2" = "$3" ]; then say "ok   $1 ($2)"; else say "FAIL $1: $2, not $3"; bad=1; fi; }
"$V" rm $M >/dev/null 2>&1; "$V" new $M "$IMAGE" && "$V" start $M --mem 4096 --cpus 2 || die start
"$V" put $M "$SRC/session/shelf-kwin-rescue" /usr/lib/shelf/shelf-kwin-rescue && "$V" put $M "$SRC/session/systemd/shelf-kwin-rescue.service" /usr/lib/systemd/user/shelf-kwin-rescue.service || die put
inside 'chmod 755 /usr/lib/shelf/shelf-kwin-rescue; ln -sf ../shelf-kwin-rescue.service /usr/lib/systemd/user/plasma-workspace.target.wants/'
for i in $(seq 60); do inside 'pgrep -f [s]ddm-greeter' >/dev/null && break; sleep 2; done; sleep 8
"$V" type $M tester; sleep 0.5; "$V" key $M ret
for i in $(seq 60); do inside 'journalctl -b --no-pager -o cat -t shelf-shell | grep "login: desktop"' >/dev/null && ok=1 && break; sleep 2; done; [ "$ok" ] || die login
sleep 15
inside 'pacman -Q shelf-shell kwin systemd; su tester -c "XDG_RUNTIME_DIR=/run/user/\$(id -u) systemctl --user is-active shelf-kwin-rescue.service"' | tee -a "$R"
K='pgrep -P $(pgrep -x kwin_wayland_wr) -x kwin_wayland'
HINT='loginctl show-session $(loginctl show-user tester -P Display) -P LockedHint'
hang() {   # $1 name, $2 expected LockedHint
    old=$(inside "$K"); check "$1: locked before" "$(inside "$HINT")" "$2"
    "$V" shot $M "$O/$1-0-before.png" >/dev/null
    inside "p=\$($K); kill -STOP \$p; echo \"<3>nouveau 0000:01:00.0: kwin_wayland[\$p]: channel 10 killed!\" > /dev/kmsg"; t=$(date +%s%N)
    if [ "$3" ]; then "$V" key $M ctrl-alt-f3; sleep 1; say "$1: Ctrl+Alt+F3 while KWin hangs: console $(inside 'fgconsole'), before $tty"; fi
    for i in $(seq 1 60); do
        ms=$(( ($(date +%s%N) - t) / 1000000 )); "$V" shot $M "$O/$1-$(printf %05d $ms).png" >/dev/null 2>&1
        [ $ms -gt 25000 ] && break; sleep 0.15
    done
    new=$(inside "$K"); [ -n "$new" ] && [ "$new" != "$old" ] && say "ok   $1: a new KWin ($old, now $new)" || { say "FAIL $1: KWin $old, now $new"; bad=1; }
    check "$1: locked after" "$(inside "$HINT")" "$2"
    check "$1: lock screens" "$(inside 'pgrep -cx kscreenlocker_g')" "$([ "$2" = yes ] && echo 1 || echo 0)"
    "$V" shot $M "$O/$1-z-after.png" >/dev/null
}
tty=$(inside fgconsole)
hang unlocked no keys
inside 'loginctl lock-sessions'; sleep 8
hang locked yes
"$V" type $M wrongpass; "$V" key $M ret; sleep 5; check "a wrong password leaves it locked" "$(inside "$HINT")" yes
"$V" shot $M "$O/wrong.png" >/dev/null
"$V" type $M tester; sleep 0.5; "$V" key $M ret; sleep 6; check "the right one opens it" "$(inside "$HINT")" no
"$V" shot $M "$O/opened.png" >/dev/null
inside 'journalctl -b --no-pager -o short-precise | grep -E "channel 10 killed|shelf-kwin-rescue|login: desktop|KWin (Wayland )?ready|kscreenlocker" | cut -c1-220' > "$O/journal.txt"
inside 'systemctl --failed --no-legend; su tester -c "XDG_RUNTIME_DIR=/run/user/\$(id -u) systemctl --user --failed --no-legend"' | tee -a "$R"
"$V" stop $M >/dev/null; [ $bad = 0 ] && say "RESULT ok" || say "RESULT FAILED"
