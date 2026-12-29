#!/usr/bin/env bash
# Capture every scenario compare.json needs at the right size, then build the side-by-side report.
#   run-compare.sh BUILD_DIR OUT_DIR
set -euo pipefail
BUILD=${1:?build dir}; OUT=${2:?out dir}
HERE=$(cd "$(dirname "$0")" && pwd)
SHOTS=$OUT/shots; mkdir -p "$SHOTS"
for want in $(python3 -c "import json,sys; print(' '.join(sorted({p['shot'] for p in json.load(open('$HERE/compare.json'))['pairs']})))"); do
  scen=${want%@*}; size=${want#*@}
  SHOT_W=${size%x*} SHOT_H=${size#*x} "$HERE/kwin-shot.sh" "$BUILD" "$SHOTS/tmp" "$scen" -- --demo >/dev/null 2>&1 || true
  mv "$SHOTS/tmp/$scen.png" "$SHOTS/$want.png" 2>/dev/null || echo "capture failed: $want" >&2
done
python3 "$HERE/compare.py" "$SHOTS" "$OUT"
