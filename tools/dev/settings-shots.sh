#!/usr/bin/env bash
# Shoot System Settings panes @2x in the nested KWin harness and build reference side-by-sides.
#   settings-shots.sh BUILD_DIR OUT_DIR [pane ...]     (default: every pane with a Golden Gate reference)
#   SHOT_MODES="light" shoots one appearance only (quicker iterations)
# Settings renders @2x (QT_SCALE_FACTOR=2 for that app only; nested KWin's --scale left the virtual output at 1,
# and a scaled shell misplaces a blur strip over the window).
# OUT_DIR/shots/<light|dark>-settings_<pane>.png, OUT_DIR/compare/<pane>.png (+ -diff.png). Never touches the live
# session: everything runs in kwin-shot.sh's private nested KWin + D-Bus.
set -uo pipefail
BUILD=${1:?build dir}; OUT=${2:?out dir}; shift 2
HERE=$(cd "$(dirname "$0")" && pwd)
PANES=("$@"); [ ${#PANES[@]} -gt 0 ] || PANES=(wifi bluetooth network battery general appearance displays menubar wallpaper notifications sound keyboard)
SCEN=(); for p in "${PANES[@]}"; do for m in ${SHOT_MODES:-light dark}; do SCEN+=("$m-settings:$p"); done; done
SHOT_SETTINGS_ENV="QT_SCALE_FACTOR=2" SHOT_W=${SHOT_W:-2400} SHOT_H=${SHOT_H:-1800} SHOT_SETTINGS_WAIT=${SHOT_SETTINGS_WAIT:-4} \
  bash "$HERE/kwin-shot.sh" "$BUILD" "$OUT/shots" "${SCEN[@]}" -- --demo
python3 "$HERE/settings-compare.py" "$OUT/shots" "$OUT/compare" "${PANES[@]}"
