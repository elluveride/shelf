#!/usr/bin/env bash
# Shell QML runtime smoke: render every surface offscreen (light and dark, plus the widget gallery) and fail on any
# QML runtime error. QML errors don't stop the shell, so without this they only show up in a user's journal.
#   qml-smoke.sh <shelf-shell binary>
set -u
bin=${1:?usage: qml-smoke.sh <shelf-shell>}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" XDG_DATA_HOME="$work/home/.local/share"
export GSETTINGS_BACKEND=memory   # the shell sets the GTK colour scheme: that went into the real dconf
# no system bus: Control Center's Bluetooth / Wi-Fi details must not reach the developer's real bluetoothd
export DBUS_SYSTEM_BUS_ADDRESS="unix:path=/nonexistent"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
status=0
# a layout with every size of the World Clock and Now Playing widgets (desktop + Notification Center), so their QML
# runs in each pass; widgets-config:worldclock opens the World Clock's Edit sheet
mkdir -p "$XDG_CONFIG_HOME/shelf"
cat > "$XDG_CONFIG_HOME/shelf/widgets.json" <<'EOF'
{"version": 1, "widgets": [
 {"kind": "worldclock", "size": "small", "place": "desktop", "col": 0, "row": 0},
 {"kind": "worldclock", "size": "medium", "place": "desktop", "col": 1, "row": 0,
  "config": {"cities": [{"name": "Phoenix", "zone": "America/Phoenix"}, {"name": "Kathmandu", "zone": "Asia/Kathmandu"}]}},
 {"kind": "worldclock", "size": "large", "place": "desktop", "col": 3, "row": 0},
 {"kind": "nowplaying", "size": "small", "place": "desktop", "col": 0, "row": 2},
 {"kind": "nowplaying", "size": "medium", "place": "desktop", "col": 1, "row": 2},
 {"kind": "nowplaying", "size": "medium", "place": "nc", "order": 0},
 {"kind": "worldclock", "size": "medium", "place": "nc", "order": 1},
 {"kind": "weather", "size": "small", "place": "nc", "order": 2}
]}
EOF
# A live shell's global shortcuts (kglobalaccel component shelf-shell) must survive these extra shells: they used to
# re-register the component and deactivate it on exit, killing Cmd+Space/Cmd+Tab in the developer's session.
shortcuts_active() {
  command -v gdbus >/dev/null || return 2
  timeout 5 gdbus call --session --dest org.kde.kglobalaccel --object-path /component/shelf_shell \
    --method org.kde.kglobalaccel.Component.isActive 2>/dev/null | grep -q true
}
shortcuts_active; live_before=$?
for args in "--dark" "--light" "--dark --open widgets-edit" "--light --open cc" "--dark --open cc:wifi" "--light --open cc:sound" "--dark --open cc:bluetooth" "--dark --open cc:focus" "--light --open cc:keylight" "--dark --open nc" "--dark --open jarvis:" "--light --open write:Hello" "--dark --open emoji" "--light --open widgets-config:weather" "--light --open widgets-config:worldclock" "--dark --open menu:apple" "--light --open about:org.shelf.finder"; do
  log="$work/run.log"
  # shellcheck disable=SC2086
  timeout 60 "$bin" --windowed --demo --grab "$work/grab" $args >"$log" 2>&1
  rc=$?
  if [ $rc -ne 0 ]; then echo "FAIL ($args): exit $rc"; tail -20 "$log"; status=1; fi
  if grep -qE 'TypeError|ReferenceError|Unable to assign|is not a type|Cannot assign to non-existent property|module .* is not installed' "$log"; then
    echo "FAIL ($args): QML runtime errors:"
    grep -E 'TypeError|ReferenceError|Unable to assign|is not a type|Cannot assign to non-existent property|module .* is not installed' "$log" \
      | sed 's/^.*qrc:/qrc:/' | sort | uniq -c | sort -rn | head -15
    status=1
  else
    echo "ok ($args)"
  fi
done
if [ $live_before -eq 0 ] && ! shortcuts_active; then
  echo "FAIL: the live shell's global shortcuts were deactivated by the smoke runs"
  status=1
fi
exit $status
