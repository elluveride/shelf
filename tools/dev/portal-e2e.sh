#!/bin/bash
# End-to-end FileChooser test inside a kwin-shot scenario (private bus, nested KWin): the real xdg-desktop-portal
# frontend, xdg-desktop-portal-shelf from the build tree and a Qt app asking through the xdgdesktopportal theme.
#   SHOT_APP_CMD='bash tools/dev/portal-e2e.sh <build> <open|open-multiple|folder|save> <start-dir>' \
#     tools/dev/kwin-shot.sh <build> <out> dark-run-<label>
# kwin-shot puts its install prefix's share/ on XDG_DATA_DIRS (shelf.portal) and etc/xdg/shelf on XDG_CONFIG_DIRS
# (kde-portals.conf), exactly how a Shelf login finds them. Logs: <out>/run-*.log.
B=$(realpath "$1"); MODE=${2:-open}; DIR=${3:-$HOME}
echo "XDG_DATA_DIRS=$XDG_DATA_DIRS"; echo "XDG_CONFIG_DIRS=$XDG_CONFIG_DIRS"; echo "XDG_CURRENT_DESKTOP=KDE"
export XDG_CURRENT_DESKTOP=KDE
"$B/bin/xdg-desktop-portal-shelf" --replace &
sleep 1
/usr/lib/xdg-desktop-portal --replace --verbose > "${PORTAL_LOG:-/dev/stderr}" 2>&1 &
# Qt's xdgdesktopportal theme reads FileChooser's version once at start-up and falls back to its own dialog
# without it, so wait until the frontend exports FileChooser (it first retries the kde backend for Settings)
for i in $(seq 60); do
  gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop \
    --method org.freedesktop.DBus.Properties.Get org.freedesktop.portal.FileChooser version >/dev/null 2>&1 && break
  sleep 0.25
done
echo "FileChooser up after $i tries"
PORTAL_TEST_DIR="$DIR" PORTAL_TEST_NAME="${PORTAL_TEST_NAME:-Untitled.png}" QT_QPA_PLATFORMTHEME=xdgdesktopportal "$B/bin/portal-test-client" "$MODE" --delay 800
wait
