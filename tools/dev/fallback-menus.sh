#!/bin/bash
# Click every enabled item of the menu bar's fallback menus (shell/menubar/Menus.js) with the real pointer in the nested
# harness, in front of a stand-in window (tools/dev/keycatcher), and compare what the window received with what the item
# promises. Never a real browser.
#   tools/dev/fallback-menus.sh BUILD OUT [firefox|chromium|electron ...]     table on stdout, exit 1 on a mismatch
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1"); out=$(realpath -m "$2"); shift 2
[ $# -gt 0 ] || set -- firefox chromium electron
bash "$here/keycatcher/build.sh" "$build/bin/shelf-keycatcher" >/dev/null
[ -x "$build/bin/shelf-fakeinput" ] || bash "$here/fakeinput/build.sh" "$build/bin/shelf-fakeinput" >/dev/null
status=0
for kind in "$@"; do
    export FBM_KIND=$kind FBM_BUILD=$build FBM_OUT=$out/$kind
    SHOT_APP_CMD="python3 '$here/fallback-menus.py'" SHOT_APP_WAIT="${FBM_WAIT:-150}" \
        bash "$here/kwin-shot.sh" "$build" "$out/$kind" "dark-run-$kind" > "$out-$kind.txt" 2>&1 || true
    cat "$out/$kind/run-dark-run-$kind.log"
    grep -q '^RESULT ok' "$out/$kind/run-dark-run-$kind.log" || status=1
done
exit $status
