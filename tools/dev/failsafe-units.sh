#!/bin/bash
# Proves the fail-safe semantics the Shelf units rely on (shelf-polkit-agent.service, xdg-desktop-portal-shelf.service:
# Restart=on-failure + RestartMode=direct + StartLimitBurst=3 + RestartPreventExitStatus=3 + OnFailure=fallback) on
# THIS systemd, with throw-away units in $XDG_RUNTIME_DIR/systemd/user (runtime-only, removed at the end; nothing
# of the real agents or portals is touched):
#   1. crash loop      -> 3 runs, then the fallback starts once
#   2. exit 3          -> 1 run, the fallback starts at once
#   3. one crash, then healthy -> restarted, no fallback
set -u
U=$XDG_RUNTIME_DIR/systemd/user; M=$(mktemp -d); mkdir -p "$U"
A=shelf-fbtest-a.service; F=shelf-fbtest-fallback.service
cleanup() { systemctl --user stop $A $F 2>/dev/null; systemctl --user reset-failed $A $F 2>/dev/null
            rm -rf "$U/$A" "$U/$A.d" "$U/$F"; systemctl --user daemon-reload; rm -rf "$M"; }
trap cleanup EXIT
unit() {   # $1 = script body of the service
cat > "$U/$A" <<EOF
[Unit]
OnFailure=$F
StartLimitIntervalSec=60
StartLimitBurst=3
[Service]
ExecStart=/bin/sh -c 'echo run >> $M/runs; $1'
Restart=on-failure
RestartMode=direct
RestartSec=1
RestartPreventExitStatus=3
EOF
cat > "$U/$F" <<EOF
[Unit]
Conflicts=$A
[Service]
Type=oneshot
ExecStart=/bin/sh -c 'echo fb >> $M/fallback'
EOF
systemctl --user daemon-reload; systemctl --user reset-failed $A $F 2>/dev/null; rm -f "$M"/runs "$M"/fallback "$M"/ok
}
n() { [ -e "$M/$1" ] && wc -l < "$M/$1" || echo 0; }
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok   $1: $2"; else echo "FAIL $1: got $2, want $3"; fail=1; fi; }
unit 'exit 1'; systemctl --user start $A; sleep 6
check "crash loop" "runs=$(n runs) fallback=$(n fallback)" "runs=3 fallback=1"
unit 'exit 3'; systemctl --user start $A; sleep 2
check "exit 3" "runs=$(n runs) fallback=$(n fallback)" "runs=1 fallback=1"
unit "[ -e $M/ok ] && exec sleep 30; touch $M/ok; exit 1"; systemctl --user start $A; sleep 3
check "one crash" "runs=$(n runs) fallback=$(n fallback) $(systemctl --user is-active $A)" "runs=2 fallback=0 active"
exit $fail
