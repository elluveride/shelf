#!/bin/bash
# Run a command on a private session bus that starts only the services in test-bus-services/ (see test-bus.conf).
#   tools/dev/test-bus.sh <command> [args...]
# SHELF_TEST_BUS=all: every installed service, for a test of KDE's own ones (kwallet-pam.py). The command then has to hand them
# the nested display (dbus-update-activation-environment), as kwin-shot.sh does.
[ "${SHELF_TEST_BUS:-}" = all ] && exec dbus-run-session -- "$@"
exec dbus-run-session --config-file="$(dirname "$(realpath "$0")")/test-bus.conf" -- "$@"
