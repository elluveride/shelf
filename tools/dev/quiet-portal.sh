# Sourced inside a nested session (its own $XDG_RUNTIME_DIR and bus): the desktop portal with nothing but Settings, answered by
# KDE's backend from this session's kdeglobals. Browsers in a Flatpak learn only there whether the desktop is dark; without it
# they are light, whatever the test says. The permission store is private too. Sets QUIET_PORTAL_PIDS.
case "$XDG_RUNTIME_DIR" in /run/user/*) echo "quiet-portal.sh: not in a real session" >&2; return 1 2>/dev/null || exit 1;; esac
_prt=$XDG_RUNTIME_DIR/portal
mkdir -p "$_prt/config/xdg-desktop-portal" "$_prt/data"
printf '[preferred]\ndefault=none\norg.freedesktop.impl.portal.Settings=kde;shelf-settings\n' | tee "$_prt/config/xdg-desktop-portal/kde-portals.conf" > "$_prt/config/xdg-desktop-portal/portals.conf"
_owned() { gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.NameHasOwner "$1" 2>/dev/null | grep -q true; }
_started() { for _ in $(seq 40); do _owned "$1" && return; sleep 0.25; done; echo "quiet-portal.sh: $1 didn't start" >&2; }
XDG_DATA_HOME=$_prt/data /usr/lib/xdg-permission-store --replace > "$_prt/store.log" 2>&1 & QUIET_PORTAL_PIDS=$!
_started org.freedesktop.impl.portal.PermissionStore
XDG_CURRENT_DESKTOP=KDE /usr/lib/xdg-desktop-portal-kde > "$_prt/kde.log" 2>&1 & QUIET_PORTAL_PIDS="$QUIET_PORTAL_PIDS $!"
for _ in $(seq 80); do   # it has its name before it has its interfaces, and the portal looks only once
  gdbus call --session --dest org.freedesktop.impl.portal.desktop.kde --object-path /org/freedesktop/portal/desktop \
    --method org.freedesktop.impl.portal.Settings.Read org.freedesktop.appearance color-scheme > "$_prt/kde.first" 2>&1 && break
  sleep 0.25
done
# --replace: something in the session has already started one, before there was a backend to ask
XDG_CURRENT_DESKTOP=KDE XDG_CONFIG_HOME=$_prt/config XDG_DATA_HOME=$_prt/data /usr/lib/xdg-desktop-portal --replace > "$_prt/portal.log" 2>&1 & QUIET_PORTAL_PIDS="$QUIET_PORTAL_PIDS $!"
for _ in $(seq 40); do
  QUIET_PORTAL_SCHEME=$(gdbus call --session --dest org.freedesktop.portal.Desktop --object-path /org/freedesktop/portal/desktop \
    --method org.freedesktop.portal.Settings.ReadOne org.freedesktop.appearance color-scheme 2>/dev/null) && break
  sleep 0.25
done
echo "portal: color-scheme ${QUIET_PORTAL_SCHEME:-NO ANSWER} (1 dark, 2 light)"
