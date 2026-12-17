#!/bin/bash
# End-to-end check of shelf-polkit-agent against the REAL polkitd, without touching the login session's agent:
# the agent registers for one throw-away process only (--process, like pkttyagent --process), and pkcheck asks
# polkitd about that process with user interaction allowed. polkitd prefers a process-subject agent over the
# session's, so the Shelf dialog shows inside the nested KWin, while the owner's own agent keeps his session.
# Nobody types a password: the dialog is cancelled (Esc via SHOT_INPUT, or the harness kills the group).
#   SHOT_APP_CMD="bash tools/dev/polkit-e2e.sh <build>" kwin-shot.sh <build> <out> dark-run-polkit
#   POLKIT_ACTION (default org.freedesktop.policykit.exec: auth_admin, so it always asks)
set -u
BUILD=$(realpath "${1:-build}")
ACTION=${POLKIT_ACTION:-org.freedesktop.policykit.exec}
sleep 300 & SUBJ=$!
trap 'kill $SUBJ $AG 2>/dev/null' EXIT
QT_FORCE_STDERR_LOGGING=1 "$BUILD/bin/shelf-polkit-agent" --process "$SUBJ" 2> >(sed 's/^/agent: /' >&2) & AG=$!
for _ in $(seq 50); do
    # registered = polkitd accepted us for SUBJ (the agent prints it); give up after 5 s
    sleep 0.1
    kill -0 $AG 2>/dev/null || { echo "agent exited early"; exit 1; }
done
echo "subject pid $SUBJ, agent pid $AG, action $ACTION"
pkcheck --process "$SUBJ" --action-id "$ACTION" -u
echo "pkcheck exit $?"
