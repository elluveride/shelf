#!/bin/bash
# The desktop's entrance after the lock screen, through a real lock and unlock of a NESTED KWin. The greeter is replaced (bind
# mount, only inside this sandbox) by a script that waits and exits 0, as the real one does after the right password: no PAM,
# no password, and with a private system bus no logind, so the owner's session can't be locked or unlocked by it.
#   UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> tools/dev/unlock-anim.sh <out> [dark|light] [reduced]
# UNLOCK_SCRIPT=lock-media-keys.py: another script of this folder in the same setup.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
[ -n "${NETMOCK_PRIVATE_SYSTEM_BUS:-}" ] || exec "$here/netmock/private-system-bus.sh" "$0" "$@"
out=$1 mode=${2:-dark} reduced=${3:-}
printf '#!/bin/sh\necho "greeter $*" >> "$XDG_RUNTIME_DIR/greeter.log"\nsleep "${FAKE_GREETER_SECS:-3}"\nexit 0\n' > "$NETMOCK_TMP/greeter"
chmod +x "$NETMOCK_TMP/greeter"
[ -z "$reduced" ] || export SHOT_SHELLCONF='[Accessibility]\nreduceMotion=true'
export SHOT_LOCKER=1 SHOT_APP_CMD="python3 $here/${UNLOCK_SCRIPT:-unlock-anim.py} $mode $reduced" SHOT_APP_WAIT=90 SHOT_APP_EXITS=1
bwrap --dev-bind / / --ro-bind "$NETMOCK_TMP/greeter" /usr/lib/kscreenlocker_greet --die-with-parent \
    bash "$here/kwin-shot.sh" "$UIDRIVE_BUILD" "$out" "$mode-run-unlock" || true
cat "$out/run-$mode-run-unlock.log"
