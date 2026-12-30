#!/bin/bash
# jarvis-local.py in a nested session without the graphics card: tools/dev/jarvis-local.sh <build> <out> light|dark
# Ollama is a stand-in (agent/tests/fake_ollama.py). Captures land in <out>, the harness's own files in <out>/run-<mode>. Exit 0 only when all checks passed.
set -u
here=$(dirname "$(realpath "$0")"); build=$(realpath "$1"); out=$(realpath -m "$2"); mode=$3
mkdir -p "$out"
export JARVIS_BACKEND=ollama JARVIS_OLLAMA_PORT=$((20000 + RANDOM % 10000)) JARVIS_MOCK_PORT=$((31000 + RANDOM % 1000))   # below the ports the system hands out
export UIDRIVE_BUILD=$build UIDRIVE_OUT=$out SHELL_WRAP="bash $here/with-uitree.sh bash $here/jarvis-wrap.sh"
export SHOT_APP_CMD="python3 $here/jarvis-local.py $mode" SHOT_APP_WAIT=400 SHOT_APP_EXITS=1
PATH=$out/run-$mode/prefix/bin:$PATH \
bwrap --dev-bind / / --tmpfs /dev/dri --die-with-parent "$here/kwin-shot.sh" "$build" "$out/run-$mode" "$mode-run-local"
log=$out/run-$mode/run-$mode-run-local.log
cat "$log"
grep -qx "RESULT ok" "$log"
