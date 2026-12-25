#!/bin/bash
# Eight hours of use in about half an hour, in a nested session of its own (soak.py says what a round is).
#   tools/dev/soak.sh <build-dir | installed prefix> <out-dir> [rounds]
# SOAK_KEEP_MS (3000): how long a closed panel stays ready, ten minutes on a real desk.
set -u
FROM=$(realpath "${1:?build dir or prefix}"); OUT=$(realpath -m "${2:?out dir}"); ROUNDS=${3:-96}
SRC=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$OUT"; rm -f "$OUT"/soak.json "$OUT"/frames
if [ ! -f "$FROM/build.ninja" ]; then export SHOT_PREFIX=$FROM; fi
export UIDRIVE_BUILD="$SRC/build" UIDRIVE_OUT="$OUT" SHELF_ASSETS="${SHELF_ASSETS:-$HOME/.local/share/shelf/apple-assets}"
[ -x "$UIDRIVE_BUILD/bin/shelf-fakeinput" ] || bash "$SRC/tools/dev/fakeinput/build.sh" "$UIDRIVE_BUILD/bin/shelf-fakeinput" > /dev/null
export SHELF_DEV_INPUT=1 SHELF_PANEL_KEEP_MS="${SOAK_KEEP_MS:-3000}" SHELF_FRAME_PROBE="$OUT/frames"
SHOT_KWIN_ARGS='--output-count 2' SHOT_W=1920 SHOT_H=1080 SHOT_APP_WAIT=20000 SHOT_APP_EXITS=1 \
  SHOT_APP_CMD="python3 '$SRC/tools/dev/soak.py' $ROUNDS" \
  bash "$SRC/tools/dev/kwin-shot.sh" "$FROM" "$OUT/shot" dark-run-soak > "$OUT/shot.log" 2>&1
cat "$OUT/shot/run-dark-run-soak.log"
grep -q "^RESULT ok" "$OUT/shot/run-dark-run-soak.log"
