#!/usr/bin/env bash
# System Settings QML smoke: open every pane and sub-pane (shelf-settings --tour) offscreen, dark and light, and fail
# on any warning. Runs on a private session bus with a temp HOME/XDG dirs, so it never talks to the developer's KWin,
# portal or shell, never hands off to a running System Settings, and never writes the real config.
#   settings-smoke.sh <shelf-settings binary> [input-fixture.json]
set -u
bin=${1:?usage: settings-smoke.sh <shelf-settings> [fixture]}
fixture=${2:-}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
       XDG_DATA_HOME="$work/home/.local/share" XDG_CACHE_HOME="$work/home/.cache"
mkdir -p "$XDG_CONFIG_HOME/shelf" "$XDG_DATA_HOME"
status=0
for mode in dark light; do
  printf '[Appearance]\nmode=%s\n' "$mode" > "$XDG_CONFIG_HOME/shelf/shell.conf"
  for fx in "" "$fixture"; do
    log="$work/run.log"
    SHELF_SETTINGS_INPUT_FIXTURE="$fx" timeout 120 dbus-run-session -- "$bin" --tour >"$log" 2>&1
    rc=$?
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
