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
# Never the owner's permission store: D-Bus-activated services inherit dbus-daemon's environment (no XDG_DATA_HOME
# here, i.e. ~/.local/share/flatpak/db), so run the store ourselves on a private data dir and check it owns the name.
export XDG_DATA_HOME=$(dirname "$XDG_RUNTIME_DIR")/data-home; mkdir -p "$XDG_DATA_HOME"
/usr/lib/xdg-permission-store --replace > /dev/null 2>&1 &
STORE=$!
for i in $(seq 40); do
  pid=$(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.GetConnectionUnixProcessID org.freedesktop.impl.portal.PermissionStore 2>/dev/null | grep -o '[0-9]\+' | tail -1)
  [ "$pid" = "$STORE" ] && break; sleep 0.25
done
[ "$pid" = "$STORE" ] || { echo "permission store is not ours (pid ${pid:-none}): refusing to run"; exit 1; }
echo "permission store: ours ($STORE, $XDG_DATA_HOME)"
# KWin hands ScreenShot2 to the binary a desktop file names (canonical Exec path): name the build tree's
APPS=$(echo "$XDG_DATA_DIRS" | cut -d: -f1)/applications; mkdir -p "$APPS"
sed "s|^Exec=.*|Exec=$B/bin/xdg-desktop-portal-shelf|" "$B/portal/org.shelf.portal.desktop" > "$APPS/org.shelf.portal.desktop"
# PORTAL_BACKEND=relay: the fail-safe instead of the Shelf backend (portal/shelf-portal-relay hands every call to
# KDE's backend, as after xdg-desktop-portal-shelf.service failed): the dialog must still come up, as KDE's
if [ "${PORTAL_BACKEND:-shelf}" = relay ]; then
  /usr/lib/xdg-desktop-portal-kde > "$(dirname "$XDG_RUNTIME_DIR")/kde-backend.log" 2>&1 &
  for i in $(seq 40); do
    gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.NameHasOwner \
      org.freedesktop.impl.portal.desktop.kde 2>/dev/null | grep -q true && break
    sleep 0.25
  done
  python3 "$(dirname "$0")/../../portal/shelf-portal-relay" &
else
  "$B/bin/xdg-desktop-portal-shelf" --replace &
fi
# the frontend builds its backend proxies at start-up: the backend's name must be on the bus first
for i in $(seq 40); do
  gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.NameHasOwner \
    org.freedesktop.impl.portal.desktop.shelf 2>/dev/null | grep -q true && break
  sleep 0.25
done
/usr/lib/xdg-desktop-portal --replace --verbose > "${PORTAL_LOG:-/dev/stderr}" 2>&1 &
# Qt's xdgdesktopportal theme reads FileChooser's version once at start-up and falls back to its own dialog
# without it, so wait until the frontend exports FileChooser (it first retries the kde backend for Settings)
for i in $(seq 60); do
  gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop \
    --method org.freedesktop.DBus.Properties.Get org.freedesktop.portal.FileChooser version >/dev/null 2>&1 && break
  sleep 0.25
done
echo "FileChooser up after $i tries"
# dialogs through the real frontend (gdbus blocks until the dialog is answered; the scenario kills it)
P="--session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop"
case $MODE in
  none) wait; exit;;   # only the portal: an app of the test asks
  appchooser) "$B/bin/portal-test-client" openuri --delay 100; wait; exit;;
  screenshot|pickcolor|account) "$B/bin/portal-test-client" $MODE --delay 100; wait; exit;;
  access) gdbus call --session --dest org.freedesktop.impl.portal.desktop.shelf --object-path /org/freedesktop/portal/desktop \
            --method org.freedesktop.impl.portal.Access.AccessDialog /org/shelf/e2e/1 org.mozilla.firefox "" \
            "Allow Firefox to share your screen?" "Firefox wants to record the contents of your screen." "" \
            "{'grant_label': <'Allow'>, 'choices': <[('remember', 'Remember this choice', @a(ss) [], 'true')]>}"; wait; exit;;
esac
PORTAL_TEST_DIR="$DIR" PORTAL_TEST_NAME="${PORTAL_TEST_NAME:-Untitled.png}" QT_QPA_PLATFORMTHEME=xdgdesktopportal "$B/bin/portal-test-client" "$MODE" --delay 800
wait
