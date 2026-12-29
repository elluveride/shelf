#!/bin/bash
# write-replace.py in a nested session without the graphics card: tools/dev/write-replace.sh <build> <out> light|dark
# Captures land in <out>, the harness's own files in <out>/run-<mode>. Exit 0 only when every check passed.
set -u
here=$(dirname "$(realpath "$0")"); build=$(realpath "$1"); out=$(realpath -m "$2"); mode=$3
mkdir -p "$out"
export UIDRIVE_BUILD=$build UIDRIVE_OUT=$out SHELL_WRAP="bash $here/with-uitree.sh bash $here/jarvis-wrap.sh"
export SHOT_APP_CMD="python3 $here/write-replace.py $mode" SHOT_APP_WAIT=240 SHOT_APP_EXITS=1
PATH=$out/run-$mode/prefix/bin:$PATH \
bwrap --dev-bind / / --tmpfs /dev/dri --die-with-parent "$here/kwin-shot.sh" "$build" "$out/run-$mode" "$mode-run-write"
log=$out/run-$mode/run-$mode-run-write.log
cat "$log"
grep -qx "RESULT ok" "$log"
