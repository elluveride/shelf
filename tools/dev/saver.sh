#!/bin/bash
# The screen saver in a REAL lock of a NESTED KWin with the real greeter (docs/screen-saver.md). It can't reach the developer's
# session or account: the system bus is private (no logind, so nothing real is locked, unlocked or suspended), and in this
# sandbox PAM has one stack of its own whose password is the word "test" (the typing cases use others). Nothing asks the real PAM or counts in faillock.
#   UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> tools/dev/saver.sh <out> <dark|light> [case...]        (saver.py says which)
# SAVER_THEME=<dir>: another lock screen (contents/lockscreen with LoginScreen.qml beside it), to compare with an older one.
# SAVER_WAIT: the most seconds the script may take (default 400).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
[ -n "${NETMOCK_PRIVATE_SYSTEM_BUS:-}" ] || exec "$here/netmock/private-system-bus.sh" "$0" "$@"
out=$(realpath -m "$1") mode=${2:-dark}; shift 2 || shift $#
export UIDRIVE_OUT=$(realpath -m "$UIDRIVE_OUT") UIDRIVE_BUILD=$(realpath "$UIDRIVE_BUILD"); mkdir -p "$UIDRIVE_OUT"
pam=$NETMOCK_TMP/pam; mkdir -p "$pam" "$NETMOCK_TMP/faillock"
# what reached PAM is written down (these passwords exist only here), SAVER_PAM/slow = seconds a check takes
export SAVER_PAM=$NETMOCK_TMP/answers; mkdir -p "$SAVER_PAM"; echo test > "$SAVER_PAM/secret"; echo 0 > "$SAVER_PAM/slow"; : > "$SAVER_PAM/tried"
cat > "$NETMOCK_TMP/check" <<E
#!/bin/sh
IFS= read -r p
printf '%s\n' "\$p" >> "$SAVER_PAM/tried"
date +%s.%N > "$SAVER_PAM/asked"
sleep "\$(cat "$SAVER_PAM/slow")"
[ "\$p" = "\$(cat "$SAVER_PAM/secret")" ]
E
chmod +x "$NETMOCK_TMP/check"
printf 'auth required pam_exec.so quiet expose_authtok %s\naccount required pam_permit.so\npassword required pam_deny.so\nsession required pam_permit.so\n' "$NETMOCK_TMP/check" > "$pam/kde"
printf 'auth required pam_deny.so\naccount required pam_deny.so\npassword required pam_deny.so\nsession required pam_deny.so\n' | tee "$pam/other" "$pam/kde-fingerprint" "$pam/kde-smartcard" > /dev/null
export PLASMA_DEFAULT_SHELL=org.shelf.lockscreen SHOT_LOCKER=1 SHOT_KWIN_ARGS="--output-count ${SAVER_OUTPUTS:-2}"
export SHOT_APP_CMD="ulimit -c 1; python3 $here/saver.py $mode $*" SHOT_APP_WAIT="${SAVER_WAIT:-400}" SHOT_APP_EXITS=1
export SHOT_SHELLCONF="${SHOT_SHELLCONF:-[ScreenSaver]\\nenabled=true}"
export SHELF_ASSETS="${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}"
bwrap --dev-bind / / --ro-bind "$pam" /etc/pam.d --ro-bind "$pam" /usr/lib/pam.d --bind "$NETMOCK_TMP/faillock" /run/faillock --die-with-parent \
    bash "$here/kwin-shot.sh" "$UIDRIVE_BUILD" "$out" "$mode-run-saver" || true
cat "$out/run-$mode-run-saver.log"
grep -q '^RESULT ok' "$out/run-$mode-run-saver.log"
