#!/bin/bash
# Clicks every control of an app in the nested harness and writes down what each one did (click-round.py), with stand-ins
# for everything outside: private buses with the netmock services, no network, no printers, a read-only home, and tools
# (pactl, systemctl, lpoptions, xdg-open ...) that only log their arguments.
#   tools/dev/click-round.sh <build> <out> <settings|appstore|screenshot> [pane or page...]
# CLICK_MODE=light|dark (dark). CLICK_BARE=1: a PC without Wi-Fi, Bluetooth, battery, mouse and sound tools.
# Result: <out>/clicks.jsonl, <out>/clicks.md, one picture per pane.
set -euo pipefail
build=$(realpath "$1"); out=$(realpath -m "$2"); app=$3; shift 3
here=$(cd "$(dirname "$0")" && pwd); src=$(cd "$here/../.." && pwd)
mkdir -p "$out"
[ -x "$build/bin/shelf-fakeinput" ] || bash "$here/fakeinput/build.sh" "$build/bin/shelf-fakeinput" > /dev/null
(flock 9; bash "$here/uitree/build.sh" "$build/uitree" > /dev/null) 9> "$build/uitree.lock"
work=$(mktemp -d /var/tmp/shelf-clicks.XXXXXX); trap 'rm -rf "$work"' EXIT
mkdir -p "$work/bin" "$work/tmp" "$work/shots"
printf '#!/bin/sh\nn=$(basename "$0")\nprintf "%%s\\n" "$n $*" >> "$CLICK_LOG"\n[ -n "${CLICK_BARE:-}" ] && exit 1\nr="%s/apps/settings/tests/fake-tools/$n"\n[ -x "$r" ] && exec "$r" "$@"\nexit 0\n' "$src" > "$work/bin/.log"
chmod +x "$work/bin/.log"
for n in pactl parec powerprofilesctl systemctl lpstat lpoptions lpadmin lp cancel checkupdates efibootmgr flatpak xdg-open pkexec sudo su timedatectl \
         localectl hostnamectl loginctl brightnessctl ddcutil balooctl6 secret-tool claude shelf-terminal shelf-update shelf-app-theme pw-play paplay canberra-gtk-play \
         nm-connection-editor bluetoothctl rfkill; do ln -s .log "$work/bin/$n"; done
uid=$(id -u)
bwrap --dev-bind / / --ro-bind "$HOME" "$HOME" --bind "$src" "$src" --bind "$build" "$build" --bind "$out" "$out" --bind "$work" "$work" \
  --tmpfs "/run/user/$uid" --chmod 0700 "/run/user/$uid" --tmpfs /run/dbus --tmpfs /run/cups --unshare-net --unshare-pid --proc /proc --die-with-parent \
  --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv WAYLAND_DISPLAY --unsetenv DISPLAY --setenv TMPDIR "$work/tmp" --chdir "$src" \
  --setenv PATH "$work/bin:$build/bin:/usr/local/bin:/usr/bin" --setenv SHELF_SETTINGS_TOOL_DIR "$work/bin" --setenv CLICK_LOG "$work/calls.log" \
  --setenv UIDRIVE_BUILD "$build" --setenv UIDRIVE_OUT "$out" --setenv CLICK_BARE "${CLICK_BARE:-}" --setenv SHELF_ASSETS "${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}" \
  --setenv SHOT_APP_CMD "python3 '$here/click-round.py' $app $*" --setenv SHOT_APP_EXITS 1 --setenv SHOT_APP_WAIT "${CLICK_LIMIT:-3000}" \
  --setenv SHOT_SHELLCONF "${CLICK_SHELLCONF:-[NotificationApps]\nFirefox\\\\\\\\name=Firefox\n[FocusModes]\nwork\\\\\\\\name=Work\nwork\\\\\\\\icon=briefcase.fill\nwork\\\\\\\\scheduleEnabled=true}" \
  --setenv NETMOCK_NO_WIFI "${CLICK_BARE:-}" --setenv NETMOCK_BLUEZ "$([ -n "${CLICK_BARE:-}" ] && echo no-adapter || echo on)" \
  "$here/netmock/shots.sh" "$build" "$work/shots" "${CLICK_MODE:-dark}-run-clicks" || true
cp "$work"/shots/run-*.log "$out/driver.log" 2>/dev/null || true
tail -3 "$out/driver.log"
