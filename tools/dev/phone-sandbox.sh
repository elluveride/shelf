#!/bin/bash
# shelf-phone-link in the sandbox of its systemd unit, as a transient unit of the running user manager, with this process's environment (a
# private bus and throwaway folders). For the tests:
#   SHELF_PHONE_LINK=<build>/bin/shelf-phone-link dbus-run-session --config-file=tools/dev/bare-bus.conf -- python3 apps/phone/tests/test_link.py tools/dev/phone-sandbox.sh Files
set -u
unit=$(dirname "$(realpath "$0")")/../../session/systemd/shelf-phone.service
case "${DBUS_SESSION_BUS_ADDRESS:-}" in ""|*/run/user/*) echo "only on a private bus" >&2; exit 2;; esac
args=()
while IFS= read -r line; do args+=(-p "$line"); done < <(sed -n '/^\[Service\]/,/^\[Install\]/p' "$unit" | grep -E '^(NoNew|Limit|Memory|Tasks|Restrict|Lock|System|UMask)')
while IFS= read -r v; do args+=(-E "$v"); done < <(env | grep -E '^(XDG_[A-Z_]*|HOME|SHELF_[A-Z_]*|DBUS_SESSION_BUS_ADDRESS|QT_[A-Z_]*|LANG)=')
name=shelf-dev-phone-$$
trap 'XDG_RUNTIME_DIR=/run/user/$(id -u) systemctl --user stop "$name"; wait; exit 0' TERM
env -u DBUS_SESSION_BUS_ADDRESS XDG_RUNTIME_DIR="/run/user/$(id -u)" systemd-run --user --pipe --wait --collect -q --unit="$name" "${args[@]}" "$(realpath "$SHELF_PHONE_LINK")" &
wait $!
