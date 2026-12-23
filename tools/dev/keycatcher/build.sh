#!/usr/bin/env bash
# Build tools/dev/keycatcher (test-only, not part of CMake/packaging). Output: $1 (default build/bin/shelf-keycatcher)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/../../../build/bin/shelf-keycatcher}
c++ -std=c++20 -O1 -fPIC "$HERE/keycatcher.cpp" -o "$OUT" $(pkg-config --cflags --libs Qt6Gui)
echo "$OUT"
