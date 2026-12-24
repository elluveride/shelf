#!/usr/bin/env bash
# Build the test-only uitree plugin into $1 (default build/uitree); use it with QT_PLUGIN_PATH=<dir>/plugins:$QT_PLUGIN_PATH
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/../../../build/uitree}
cmake -S "$HERE" -B "$OUT" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo > /dev/null
cmake --build "$OUT"
