#!/usr/bin/env bash
# run-install.sh: test Shelf's install.sh end to end on a fresh copy of the blank Arch VM.
#
#   bash tools/vm/run-install.sh [all]     (as root in WSL2 'archlinux'; run make-base.sh first)
#   bash tools/vm/run-install.sh boot|copy|install|wait-sddm|login|shot NAME|ssh [cmd]|stop
#
# 'all' = fresh overlay -> boot -> copy source + asset pack -> install.sh as 'tester' (sudo password typed by
# expect, exactly once like a human; tester has no NOPASSWD) -> wait for install.sh's reboot -> wait for SDDM ->
# screenshot login -> type password + Enter through the virtual keyboard -> screenshot the desktop.
# Takes ~20-30 min under KVM (build ~7.5 min). Needs >= 20 GB free on the WINDOWS drive (see README): run it with
# setsid nohup and follow $VM_DIR/logs/run-*.log; the install.sh transcript is $VM_DIR/logs/install-*.log.
#
# Environment:
#   SHELF_SRC=/mnt/c/Users/tanne/Documents/MacArch/wt-merge   Shelf source folder copied to ~/shelf-src in the VM
#   SHELF_ASSETS_DIR=/mnt/c/Users/tanne/Documents/MacArch/shelf/apple-assets   copied to ~/shelf-src/apple-assets
#                                                     (as the owner will have it next to install.sh); '' = none
#   SHOTS=/mnt/c/Users/tanne/Documents/MacArch/screenshots   where vm-*.png land
#   VM_DIR=/root/shelf-vm  VM_CPUS=6  VM_MEM=6144  SSH_PORT=2222  RES=1440x900 (virtio-vga xres/yres)
#   INSTALL_ENV="SHELF_SKIP_FONTS=1 ..."  extra env for install.sh;  KEEP_OVERLAY=1 reuse the current overlay
#   INSTALL_SH=/path/install.sh   copy this install.sh over the one from SHELF_SRC (test a fix on another tree)
set -Eeuo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
VM_DIR=${VM_DIR:-/root/shelf-vm}
SHELF_SRC=${SHELF_SRC:-/mnt/c/Users/tanne/Documents/MacArch/wt-merge}
SHELF_ASSETS_DIR=${SHELF_ASSETS_DIR-/mnt/c/Users/tanne/Documents/MacArch/shelf/apple-assets}
SHOTS=${SHOTS:-/mnt/c/Users/tanne/Documents/MacArch/screenshots}
VM_CPUS=${VM_CPUS:-6}; VM_MEM=${VM_MEM:-6144}; SSH_PORT=${SSH_PORT:-2222}
BASE="$VM_DIR/base.qcow2"; DISK="$VM_DIR/run.qcow2"; VARS="$VM_DIR/run-OVMF_VARS.fd"
QMP="$VM_DIR/qmp.sock"; PID="$VM_DIR/qemu.pid"; KEY="$VM_DIR/id_ed25519"
LOGS="$VM_DIR/logs"; TS=$(date +%Y%m%d-%H%M%S)
OVMF_CODE=/usr/share/edk2/x64/OVMF_CODE.4m.fd; OVMF_VARS=/usr/share/edk2/x64/OVMF_VARS.4m.fd
mkdir -p "$LOGS" "$SHOTS"

log() { printf '[%s] %s\n' "$(date +%H:%M:%S)" "$*"; }
SSH_OPTS=(-i "$KEY" -p "$SSH_PORT" -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR
          -o ConnectTimeout=5 -o ServerAliveInterval=15 -o ServerAliveCountMax=8)
vssh() { ssh "${SSH_OPTS[@]}" tester@127.0.0.1 "$@"; }
qmp() { python3 "$HERE/qmp.py" "$QMP" "$@"; }
running() { [ -f "$PID" ] && kill -0 "$(cat "$PID")" 2>/dev/null; }

wait_ssh() {  # wait_ssh <timeout_s>
  local t=0
  until vssh true 2>/dev/null; do
    sleep 5; t=$((t + 5))
    running || { log "QEMU exited"; return 1; }
    [ $t -lt "$1" ] || { log "ssh not up after ${1}s"; return 1; }
  done
}

do_boot() {
  running && { log "VM already running (pid $(cat "$PID"))"; return 0; }
  [ -f "$BASE" ] || { echo "no $BASE: run make-base.sh first" >&2; exit 1; }
  # WSL's / reports the virtual disk size (~1 TB) but lives in ext4.vhdx on C:. A full run writes ~12-15 GB into
  # the overlay; if C: fills up, the vhdx can't grow and the whole WSL VM dies (every distro, every agent).
  local c_free; c_free=$(df -Pk /mnt/c 2>/dev/null | awk 'NR==2 {print int($4/1048576)}')
  if [ -n "$c_free" ] && [ "$c_free" -lt "${MIN_HOST_FREE_GB:-20}" ] && [ "${IGNORE_SPACE:-0}" != 1 ]; then
    echo "Only ${c_free} GB free on the Windows drive (need ${MIN_HOST_FREE_GB:-20}; IGNORE_SPACE=1 to override)" >&2; exit 1
  fi
  if [ "${KEEP_OVERLAY:-0}" != 1 ] || [ ! -f "$DISK" ]; then
    log "fresh overlay $DISK on $BASE"
    rm -f "$DISK"; qemu-img create -q -f qcow2 -F qcow2 -b "$BASE" "$DISK"
    cp "$OVMF_VARS" "$VARS"
  fi
  rm -f "$QMP"
  qemu-system-x86_64 -name shelf-vm -machine q35,accel=kvm -cpu host -smp "$VM_CPUS" -m "$VM_MEM" \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" -drive if=pflash,format=raw,file="$VARS" \
    -drive file="$DISK",if=virtio,format=qcow2,discard=unmap,cache=unsafe \
    -device virtio-vga,xres="${RES%x*}",yres="${RES#*x}" -display none \
    -device qemu-xhci -device usb-tablet \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:"$SSH_PORT"-:22 -device virtio-net-pci,netdev=n0 \
    -device virtio-rng-pci \
    -serial file:"$LOGS/serial-$TS.log" -qmp unix:"$QMP",server=on,wait=off \
    -pidfile "$PID" -daemonize
  log "QEMU started (pid $(cat "$PID")), serial log $LOGS/serial-$TS.log"
  wait_ssh 300
  log "ssh up: $(vssh 'uname -r; systemd-detect-virt' | tr '\n' ' ')"
}
RES=${RES:-1440x900}

do_copy() {
  [ -f "$SHELF_SRC/install.sh" ] || { echo "SHELF_SRC=$SHELF_SRC has no install.sh" >&2; exit 1; }
  log "copying $SHELF_SRC -> ~/shelf-src (no .git: worktree .git files point outside the VM)"
  vssh 'rm -rf ~/shelf-src && mkdir -p ~/shelf-src'
  tar -C "$SHELF_SRC" -cf - --exclude=./.git --exclude=./build --exclude='./build-*' --exclude=./apple-assets \
      --exclude=./design/reference-pack --exclude='./packaging/arch/*/src' --exclude='./packaging/arch/*/pkg' \
      --exclude='*.pkg.tar.zst' . | vssh 'tar -xf - -C ~/shelf-src'
  if [ -n "$SHELF_ASSETS_DIR" ] && [ -d "$SHELF_ASSETS_DIR" ]; then
    log "copying asset pack $SHELF_ASSETS_DIR -> ~/shelf-src/apple-assets (private; stays in the VM)"
    tar -C "$SHELF_ASSETS_DIR" -cf - . | vssh 'mkdir -p ~/shelf-src/apple-assets && tar -xf - -C ~/shelf-src/apple-assets'
  fi
  if [ -n "${INSTALL_SH:-}" ]; then   # test a fixed install.sh against another source tree
    log "overriding ~/shelf-src/install.sh with $INSTALL_SH"
    vssh 'cat > ~/shelf-src/install.sh' <"$INSTALL_SH"
  fi
  vssh 'du -sh ~/shelf-src ~/shelf-src/apple-assets 2>/dev/null'
}

do_install() {
  local ilog="$LOGS/install-$TS.log"
  log "running install.sh as tester (transcript: $ilog)"
  # A real terminal (ssh -tt) so sudo prompts like it does for the owner; expect types the password whenever
  # sudo asks. Disconnect at the end is install.sh's own reboot.
  INSTALL_ENV="${INSTALL_ENV:-}" expect -f - "$KEY" "$SSH_PORT" >"$ilog" 2>&1 <<'EXP' || true
set timeout -1
log_user 1
spawn ssh -tt -i [lindex $argv 0] -p [lindex $argv 1] -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
  -o LogLevel=ERROR -o ServerAliveInterval=15 -o ServerAliveCountMax=8 tester@127.0.0.1 \
  "env $env(INSTALL_ENV) bash ~/shelf-src/install.sh; echo INSTALL_EXIT=\$?"
expect {
  -re {\[sudo\] password for tester: ?$} { send "tester\r"; exp_continue }
  -re {Sorry, try again} { exp_continue }
  eof
}
EXP
  grep -a 'INSTALL_EXIT=' "$ilog" | tail -1 || true
  log "install.sh session ended; last lines:"; tail -n 15 "$ilog" | sed 's/\r//; s/^/    /'
}

do_wait_sddm() {
  log "waiting for the reboot and SDDM"
  local t=0
  # install.sh reboots ~15 s after 'Done'; give ssh time to drop first.
  sleep 30
  wait_ssh 600
  until [ "$(vssh 'systemctl is-active sddm' 2>/dev/null)" = active ]; do
    sleep 5; t=$((t + 5)); [ $t -lt 300 ] || { log "sddm not active"; vssh 'systemctl status sddm --no-pager; journalctl -b -u sddm --no-pager | tail -40' || true; return 1; }
  done
  log "sddm active; boot: $(vssh 'systemctl is-system-running; cat /proc/cmdline' | tr '\n' ' ')"
  vssh 'cat $(ls -t ~/.local/state/shelf/install-*.log | head -1)' >"$LOGS/install-$TS-vm.log" 2>/dev/null || true
  log "VM-side install log: $LOGS/install-$TS-vm.log"
  sleep 25   # greeter start + first frame under llvmpipe
}

do_shot() {  # do_shot <name>
  local out="$SHOTS/vm-$1.png"
  qmp screendump "$VM_DIR/shot-$1.png"
  cp "$VM_DIR/shot-$1.png" "$out"
  log "screenshot $out"
}

do_login() {
  log "logging in through the greeter (password + Enter)"
  qmp click 720 450 "${RES%x*}" "${RES#*x}" || true   # focus the greeter; harmless on the background
  sleep 2
  qmp type tester; sleep 1; qmp key ret
  local t=0
  until vssh 'pgrep -u tester -x kwin_wayland >/dev/null' 2>/dev/null; do
    sleep 5; t=$((t + 5)); [ $t -lt 120 ] || { log "no kwin_wayland for tester after 120s"; break; }
  done
  sleep 60
}

case "${1:-all}" in
  boot) do_boot ;;
  copy) do_copy ;;
  install) do_install ;;
  wait-sddm) do_wait_sddm ;;
  login) do_login ;;
  shot) do_shot "${2:?name}" ;;
  ssh) shift; vssh "$@" ;;
  stop) running && { qmp powerdown || true; sleep 20; running && kill "$(cat "$PID")"; }; log stopped ;;
  all)
    exec > >(tee -a "$LOGS/run-$TS.log") 2>&1
    log "SHELF_SRC=$SHELF_SRC SHELF_ASSETS_DIR=${SHELF_ASSETS_DIR:-none} cpus=$VM_CPUS mem=$VM_MEM"
    if running; then qmp quit || kill "$(cat "$PID")"; sleep 3; fi
    do_boot; do_copy
    SECONDS=0; do_install; log "install.sh took $((SECONDS / 60)) min"
    do_wait_sddm || { do_shot boot-fail; exit 1; }
    do_shot login
    do_login; do_shot desktop
    vssh 'loginctl list-sessions --no-legend; pgrep -a -u tester "kwin|shelf" | head' || true
    log "done" ;;
  *) sed -n '2,20p' "$0"; exit 2 ;;
esac
