#!/bin/bash
# Settings > Users & Groups with Shelf's real password dialog, and Switch User, in a NESTED session. Nothing here can reach the real
# accounts: the system bus is private with mock-accounts.py (AccountsService, logind, SDDM) and mock-polkit.py, and inside this
# sandbox /run/polkit (the PAM helper's socket), /etc/passwd (a second person, "sam") and the lock screen's program are stand-ins.
#   UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<existing dir> tools/dev/users-e2e.sh <out> [dark|light]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
[ -n "${NETMOCK_PRIVATE_SYSTEM_BUS:-}" ] || exec "$here/netmock/private-system-bus.sh" "$0" "$@"
out=$1 mode=${2:-dark}
mkdir -p "$NETMOCK_TMP/polkit" "$NETMOCK_TMP/homes/sam"
printf '#!/bin/sh\nsleep "${FAKE_GREETER_SECS:-4}"\nexit 0\n' > "$NETMOCK_TMP/greeter"
chmod +x "$NETMOCK_TMP/greeter"
{ cat /etc/passwd; echo "sam:x:$(($(id -u) + 1)):$(id -g):Sam Lee:/home/sam:/usr/bin/bash"; } > "$NETMOCK_TMP/passwd"
export SHOT_LOCKER=1 SHOT_APP_CMD="python3 $here/users-e2e.py $mode" SHOT_APP_WAIT=400 SHOT_APP_EXITS=1
export SHOT_CC='{"version":1,"items":[{"id":"wifi","col":0,"row":0},{"id":"switchuser","col":2,"row":0},{"id":"lockscreen","col":3,"row":0}]}'
export SHELL_WRAP="env QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1"
bwrap --dev-bind / / --bind "$NETMOCK_TMP/polkit" /run/polkit --ro-bind "$NETMOCK_TMP/passwd" /etc/passwd \
    --ro-bind "$NETMOCK_TMP/greeter" /usr/lib/kscreenlocker_greet --die-with-parent \
    bash "$here/kwin-shot.sh" "$UIDRIVE_BUILD" "$out" "$mode-run-users" || true
cat "$out/run-$mode-run-users.log"
grep -q "^RESULT ok" "$out/run-$mode-run-users.log"
