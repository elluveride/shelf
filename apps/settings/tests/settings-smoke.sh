#!/usr/bin/env bash
# System Settings QML smoke: open every pane and sub-pane (shelf-settings --tour) offscreen, dark and light, and fail
# on any warning. Runs on a private session bus with a temp HOME/XDG dirs, so it never talks to the developer's KWin,
# portal or shell, never hands off to a running System Settings, and never writes the real config.
# The fixture pass also points the Sound/Battery backends at fake pactl/powerprofilesctl (tests/fake-tools) and seeds
# notification apps and a Night Shift schedule, so those lists render with rows; opening panes must never write.
#   settings-smoke.sh <shelf-settings binary> [input-fixture.json] [fake-tools dir]
set -u
bin=${1:?usage: settings-smoke.sh <shelf-settings> [fixture] [fake-tools]}
fixture=${2:-}
tools=${3:-}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
       XDG_DATA_HOME="$work/home/.local/share" XDG_CACHE_HOME="$work/home/.cache"
# no system bus: the Bluetooth pane searches for devices while it's open, never on the developer's real adapter
export DBUS_SYSTEM_BUS_ADDRESS="unix:path=/nonexistent"
export SHELF_AGENT_CLAUDE=/nonexistent/claude   # never the developer's signed-in CLI (found through PATH)
mkdir -p "$XDG_CONFIG_HOME/shelf" "$XDG_DATA_HOME" "$work/no-tools"
status=0
for mode in dark light; do
  for fx in "" "$fixture"; do
    printf '[Appearance]\nmode=%s\n' "$mode" > "$XDG_CONFIG_HOME/shelf/shell.conf"
    rm -f "$XDG_CONFIG_HOME/kwinrc" "$XDG_CONFIG_HOME/knighttimerc"
    faketools="$work/no-tools"   # plain pass: no pactl/powerprofilesctl at all (the "unavailable" states)
    if [ -n "$fx" ] && [ -n "$tools" ]; then
      faketools=$tools
      printf '[FocusModes]\nwork\\name=Work\nwork\\icon=briefcase.fill\nwork\\color=cyan\nwork\\scheduleEnabled=true\nwork\\apps=Firefox|Firefox\n' \
        >> "$XDG_CONFIG_HOME/shelf/shell.conf"
      printf '[NotificationApps]\norg.kde.dolphin\\name=Dolphin\norg.kde.dolphin\\style=alerts\nFirefox\\name=Firefox\nFirefox\\allow=false\n' \
        >> "$XDG_CONFIG_HOME/shelf/shell.conf"
      printf '[NightColor]\nActive=true\nMode=DarkLight\nNightTemperature=3400\n' > "$XDG_CONFIG_HOME/kwinrc"
      printf '[General]\nSource=Times\n[Times]\nSunsetStart=21:30:00\nSunriseStart=06:45:00\n' > "$XDG_CONFIG_HOME/knighttimerc"
    fi
    log="$work/run.log"
    : > "$work/writes.log"
    SHELF_FAKE_LOG="$work/writes.log" SHELF_SETTINGS_TOOL_DIR="$faketools" SHELF_SETTINGS_INPUT_FIXTURE="$fx" \
      timeout 120 dbus-run-session --config-file="$(dirname "$(realpath "$0")")/../../../tools/dev/bare-bus.conf" -- "$bin" --tour >"$log" 2>&1
    rc=$?
    if [ -s "$work/writes.log" ]; then
      echo "FAIL: opening panes changed settings:"; cat "$work/writes.log"; status=1
    fi
    label="$mode${fx:+ +fixture}"
    if [ $rc -ne 0 ]; then
      echo "FAIL ($label): exit $rc"
      grep -E '^WARNING|tour:' "$log" | sort | uniq -c | sort -rn | head -25
      status=1
    else
      echo "ok ($label)"
    fi
  done
done
exit $status
