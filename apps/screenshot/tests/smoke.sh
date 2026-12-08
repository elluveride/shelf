#!/usr/bin/env bash
set -eu
log=$(mktemp)
trap 'rm -f "$log"' EXIT
timeout 5s env QT_QPA_PLATFORM=offscreen "$1" >"$log" 2>&1 || status=$?
cat "$log"
if grep -Eq 'failed to load component|unavailable|No such file or directory|Unable to assign \[undefined\]|ReferenceError|TypeError|Cannot assign to non-existent property' "$log"; then exit 1; fi
[ "${status:-0}" -eq 124 ]
