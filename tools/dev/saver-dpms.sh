#!/bin/bash
# saver.sh's cost and wake cases with displays that really turn off. KWin's virtual displays ignore that; the ones it shows as windows
# stop drawing like real ones. So: a nested KWin in a window of another nested KWin.
#   tools/dev/saver-dpms.sh <build-dir> <out> <captures-dir>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$1") out=$(realpath -m "$2") shots=$(realpath -m "$3")
export SHELF_ASSETS="${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}" SAVER_BUILD="$build" SAVER_SHOTS="$shots" SAVER_OUT="$out" SAVER_HERE="$here"
rm -rf "$out"; mkdir -p "$out/shim" "$shots"
cat > "$out/shim/kwin_wayland" <<'E'
#!/bin/bash
a=(); for x in "$@"; do [ "$x" = --virtual ] || a+=("$x"); done
exec env WAYLAND_DISPLAY="$SAVER_OUTER" "$(PATH=${PATH#*:} command -v kwin_wayland)" --wayland-display "$SAVER_OUTER" "${a[@]}"
E
cat > "$out/inner.sh" <<'E'
#!/bin/bash
export SAVER_OUTER="$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" PATH="$SAVER_OUT/shim:$PATH"
unset SHOT_W SHOT_H SHOT_APP_CMD SHOT_APP_WAIT SHOT_APP_EXITS
SAVER_OUTPUTS=1 SAVER_DPMS=1 SAVER_WAIT=240 UIDRIVE_BUILD=$SAVER_BUILD UIDRIVE_OUT=$SAVER_SHOTS "$SAVER_HERE/saver.sh" "$SAVER_OUT/inner" dark cost wake
E
chmod +x "$out/shim/kwin_wayland" "$out/inner.sh"
SHOT_W=1600 SHOT_H=1000 SHOT_APP_EXITS=1 SHOT_APP_WAIT=300 SHOT_APP_CMD="$out/inner.sh" "$here/kwin-shot.sh" "$build" "$out/outer" dark-run-dpms || true
cat "$out/outer/run-dark-run-dpms.log"
grep -q '^RESULT ok' "$out/outer/run-dark-run-dpms.log"
