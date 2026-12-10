#!/usr/bin/env bash
# Shell QML runtime smoke: render every surface offscreen (light and dark, plus the widget gallery) and fail on any
# QML runtime error. QML errors don't stop the shell, so without this they only show up in a user's journal.
#   qml-smoke.sh <shelf-shell binary>
set -u
bin=${1:?usage: qml-smoke.sh <shelf-shell>}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export QT_QPA_PLATFORM=offscreen HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" XDG_DATA_HOME="$work/home/.local/share"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
status=0
for args in "--dark" "--light" "--dark --open widgets-edit" "--light --open cc" "--dark --open nc" "--dark --open jarvis:" "--light --open widgets-config:weather"; do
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
exit $status
