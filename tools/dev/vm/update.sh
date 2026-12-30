#!/bin/bash
# The owner's way from one Shelf to the next, and back, in a virtual machine: a used older Shelf, install-shelf.sh from inside the
# running session, two restarts, then rollback-shelf.sh and a restart. Shows what changed in the settings and takes pictures.
#   tools/dev/vm/update.sh IMAGE OLD-PACKAGES NEW-PACKAGES OUT      5 to 10 minutes; ends in ALLDONE
# IMAGE: a machine where the older version was used (settings changed, Dock arranged, the Setup Assistant gone through), kept with
# "vm.py freeze" after logging out, with a copy of that state in it: cp -a ~tester/.config ~tester/.local /root/before/
# Versions up to r742 draw nothing in a virtual machine unless vgem is loaded before the login and SHELF_EARLY_KWIN=0 is set.
[ $# = 4 ] || { sed -n '2,8p' "$0"; exit 2; }
V=$(dirname "$(readlink -f "$0")")/vm.py; M=update; OLD=$2; NEW=$3; OUT=$4; C=~/.cache/shelf-dev; mkdir -p "$OUT"
r() { timeout 1500 "$V" run $M "$1"; }
up() { for _ in $(seq 100); do timeout 8 "$V" run $M true 2>/dev/null && return; sleep 2; done; echo "no answer"; exit 1; }
greeter() { for _ in $(seq 60); do r 'pgrep -f [s]ddm-greeter' >/dev/null && { sleep 8; return; }; sleep 2; done; echo "no login screen"; exit 1; }
login() {
  "$V" type $M tester; sleep 0.5; "$V" key $M ret
  for _ in $(seq 50); do r 'journalctl -b --no-pager -o cat -t shelf-shell | grep -q "login: desktop"' && break; sleep 2; done
  sleep 6; echo "$1: $(r 'journalctl -b --no-pager -o cat -t shelf-shell | grep "^login: desktop"')"; "$V" shot $M "$OUT/$1.png"
}
again() { r 'systemctl reboot'; sleep 8; up; greeter; }
facts() {
  r 'cd /home/tester; diff -r /root/before/.config .config | cut -c1-200; diff -rq /root/before/.local/share/shelf .local/share/shelf; systemctl list-unit-files --state=enabled --no-legend | sort | diff /root/units -
     echo "music service in the settings (none: YouTube Music, as before there was a choice): $(grep -A9 "^\[Music\]" .config/shelf/shell.conf | grep ^service)"
     echo "Setup Assistant: $(pgrep -a shelf-setup || echo stays closed)"; ls -R Desktop; systemctl --failed --no-legend
     journalctl -b --no-pager -o cat | grep -E "TypeError|ReferenceError|Unable to assign|dumped core|is not a type" | grep -v guest-exec | sort | uniq -c'
}
"$V" rm $M; "$V" new $M "$1" && "$V" start $M || exit 1; greeter
r 'echo "Defaults:tester !authenticate" > /etc/sudoers.d/t; mkdir -p /home/tester/.cache/shelf-dev/{pkgs,rollback}; systemctl list-unit-files --state=enabled --no-legend | sort > /root/units'
"$V" put $M "$NEW"/*.pkg.tar.zst /home/tester/.cache/shelf-dev/pkgs/; "$V" put $M "$OLD"/*.pkg.tar.zst /home/tester/.cache/shelf-dev/rollback/
"$V" put $M $C/install-shelf.sh $C/rollback-shelf.sh /home/tester/.cache/shelf-dev/
r 'rm -f /home/tester/.cache/shelf-dev/*/*-debug-*; chown -R tester: /home/tester/.cache; chmod +x /home/tester/.cache/shelf-dev/*.sh'
r 'echo vgem > /etc/modules-load.d/vgem.conf; grep -q SHELF_EARLY_KWIN /home/tester/.bash_profile || echo "export SHELF_EARLY_KWIN=0" >> /home/tester/.bash_profile'
again; login 1-before
r 'runuser -l tester -c "yes \"\" | ~/.cache/shelf-dev/install-shelf.sh" 2>&1 | tail -4; pacman -Q shelf-shell'; "$V" shot $M "$OUT/2-installed.png"
r 'sed -i /SHELF_EARLY_KWIN/d /home/tester/.bash_profile; rm -f /etc/modules-load.d/vgem.conf'
again; login 3-after; again; login 4-after-again; echo "== changed since the older version"; facts
r 'runuser -l tester -c "yes \"\" | ~/.cache/shelf-dev/rollback-shelf.sh" 2>&1 | tail -2; pacman -Q shelf-shell; echo "export SHELF_EARLY_KWIN=0" >> /home/tester/.bash_profile; echo vgem > /etc/modules-load.d/vgem.conf'
again; login 5-back; echo "== changed after going back"; facts; "$V" stop $M; echo ALLDONE
