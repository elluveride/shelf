#!/bin/bash
# calendar-e2e.py in a nested session without the graphics card: tools/dev/calendar-e2e.sh <build> <out> light|dark
# Captures land in <out>, the harness's own files in <out>/run-<mode>. Exit 0 only when every check passed.
set -u
here=$(dirname "$(realpath "$0")"); build=$(realpath "$1"); out=$(realpath -m "$2"); mode=$3
mkdir -p "$out"
export UIDRIVE_BUILD=$build UIDRIVE_OUT=$out JARVIS_DATA_HOME=$out/run-$mode/home/.local/share
export SHELL_WRAP="bash $here/jarvis-wrap.sh" SHOT_APP_CMD="python3 $here/calendar-e2e.py $mode" SHOT_APP_WAIT=400 SHOT_APP_EXITS=1
export SHOT_WIDGETS='{"version":1,"widgets":[{"kind":"calendar","size":"small","place":"desktop","col":0,"row":0},{"kind":"calendar","size":"medium","place":"desktop","col":1,"row":0},{"kind":"calendar","size":"large","place":"desktop","col":0,"row":1},{"kind":"calendar","size":"small","place":"nc","order":0},{"kind":"weather","size":"small","place":"nc","order":1},{"kind":"calendar","size":"large","place":"nc","order":2}]}'
PATH=$out/run-$mode/prefix/bin:$PATH \
bwrap --dev-bind / / --tmpfs /dev/dri --die-with-parent "$here/kwin-shot.sh" "$build" "$out/run-$mode" "$mode-run-calendar"
log=$out/run-$mode/run-$mode-run-calendar.log
cat "$log"
grep -qx "RESULT ok" "$log"
