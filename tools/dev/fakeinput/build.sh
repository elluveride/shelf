#!/usr/bin/env bash
# Build tools/dev/fakeinput (test-only, not part of CMake/packaging). Output: $1 (default build/bin/shelf-fakeinput)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/../../../build/bin/shelf-fakeinput}
GEN=$(mktemp -d)
XML=/usr/share/plasma-wayland-protocols/fake-input.xml
wayland-scanner client-header "$XML" "$GEN/fake-input-client-protocol.h"
wayland-scanner private-code "$XML" "$GEN/fake-input-protocol.c"
cc -c -o "$GEN/proto.o" "$GEN/fake-input-protocol.c" $(pkg-config --cflags wayland-client)
c++ -std=c++20 -O1 -I"$GEN" "$HERE/fakeinput.cpp" "$GEN/proto.o" -o "$OUT" $(pkg-config --cflags --libs wayland-client)
rm -rf "$GEN"
echo "$OUT"
