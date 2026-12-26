#!/bin/bash
# The performance budgets of IDEA.md 11.1, each measured the same way every time: budget, value, pass or fail.
#   tools/dev/budgets.sh <build-dir> <out-dir> [nested|live|jarvis ...]        (default: all three; about 6 min)
#   BUDGET_PREFIX=<dir> tools/dev/budgets.sh ...    measure an installed prefix instead (an older build to compare with)
# nested  frames, glass, Spotlight and the shell's own memory and CPU in a private KWin on the real graphics card, at the size
#         and rate of the owner's main screen (BUDGET_SIZE=1920x1080 BUDGET_MHZ=239760), 10 windows. Its output is virtual: what the card and KWin need is real, the cable and the monitor are not in it.
# live    memory of the session somebody is using right now and its shell's CPU, and the logins in the journal. Only reads /proc and the journal.
# jarvis  the daemon's engine against agent/tests/mock_api.py: Jarvis's own share. The real model and the network come on top.
# Results: <out-dir>/budgets.json and the table. Exit code 1 if something is over its budget.
# Compilers running at the same time spoil the nested figures: it waits up to BUDGET_WAIT s (300) for a quiet computer.
set -u
SIZE=${BUDGET_SIZE:-1920x1080}
BUILD=$(realpath "${1:?build dir}"); OUT=$(realpath -m "${2:?out dir}"); shift 2
WHAT=" ${*:-nested live jarvis} "
SRC=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$OUT"; rm -f "$OUT"/part-*.json
case $WHAT in *" live "*) python3 "$SRC/tools/dev/budgets.py" live "$OUT/part-live.json" ;; esac
case $WHAT in *" jarvis "*) PYTHONPATH="$SRC/agent:$SRC/agent/tests" python3 "$SRC/tools/dev/budgets.py" jarvis "$OUT/part-jarvis.json" ;; esac
case $WHAT in *" nested "*)
  python3 "$SRC/tools/dev/budgets.py" quiet "${BUDGET_WAIT:-300}" || echo "!! The computer is busy: the nested figures are too high."
  export UIDRIVE_BUILD="$BUILD" UIDRIVE_OUT="$OUT"
  [ -x "$BUILD/bin/shelf-fakeinput" ] || bash "$SRC/tools/dev/fakeinput/build.sh" "$BUILD/bin/shelf-fakeinput" > /dev/null
  SHOT_PREFIX="${BUDGET_PREFIX:-}" SHOT_W="${SIZE%x*}" SHOT_H="${SIZE#*x}" SHOT_SHELLCONF="[Dock]\nmagnification=true" \
    SHOT_KWINRC="[Effect-shelf-glass]\nQuality=full" SHOT_APP_WAIT=600 SHOT_APP_EXITS=1 \
    SHOT_APP_CMD="python3 '$SRC/tools/dev/budgets.py' nested '$OUT/part-nested.json'" \
    bash "$SRC/tools/dev/kwin-shot.sh" "$BUILD" "$OUT/shot" dark-run-budgets > "$OUT/nested.log" 2>&1
  [ -f "$OUT/part-nested.json" ] || { echo "!! The nested run failed:"; tail -n 5 "$OUT/shot/run-dark-run-budgets.log" "$OUT/nested.log"; }
  SHOT_PREFIX="${BUDGET_PREFIX:-}" SHOT_W="${SIZE%x*}" SHOT_H="${SIZE#*x}" bash "$SRC/tools/dev/glass-bench.sh" "$BUILD" "$OUT/glass" cc nc spotlight dock menu > "$OUT/glass.log" 2>&1 ;;
esac
python3 "$SRC/tools/dev/budgets.py" table "$OUT"
