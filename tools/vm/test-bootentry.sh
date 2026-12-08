#!/usr/bin/env bash
# test-bootentry.sh: quick check (~1 min, ~50 MB of overlay writes) of install.sh's kernel-cmdline edit on the
# blank base VM, whose ESP is mounted at /boot with dmask=0077 like archinstall's. Runs the real backup_file /
# add_cmdline functions and the loader-entry block extracted from install.sh (INSTALL_SH, default the one next to
# this repo) as 'tester' with sudo, then prints the resulting entries. Needs: make-base.sh done, VM not running.
#
#   bash tools/vm/test-bootentry.sh [path/to/install.sh]
set -Eeuo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
INSTALL_SH=${1:-$HERE/../../install.sh}
VM_DIR=${VM_DIR:-/root/shelf-vm}
export SHELF_ASSETS_DIR='' SHELF_SRC=$HERE/../..
bash "$HERE/run-install.sh" boot
T=$(mktemp)
{
  echo 'set -Eeuo pipefail; WARNINGS=(); warn() { echo "WARN: $*"; }; BACKUP=/root/shelf-backup/install/test'
  sed -n '/^backup_file() {/,/^}/p; /^add_cmdline() {/,/^}/p' "$INSTALL_SH"
  echo 'cmdline_done=0'
  # the bootloader block, from the systemd-boot entries up to the "not recognised" warning
  sed -n '/esp=\$(.*bootctl --print-esp-path/,/Bootloader not recognised/p' "$INSTALL_SH" | sed '/^[[:space:]]*#/d'
  echo 'echo "cmdline_done=$cmdline_done"; sudo sh -c "grep -H ^options /boot/loader/entries/*.conf; cat $BACKUP/manifest"'
} >"$T"
bash "$HERE/run-install.sh" ssh 'cat > /tmp/bootentry-test.sh' <"$T"
expect -f - "$VM_DIR/id_ed25519" <<'EXP'
set timeout 120
spawn ssh -tt -i [lindex $argv 0] -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR tester@127.0.0.1 "bash /tmp/bootentry-test.sh"
expect {
  -re {password for tester: ?$} { send "tester\r"; exp_continue }
  eof
}
EXP
rm -f "$T"
bash "$HERE/run-install.sh" stop
