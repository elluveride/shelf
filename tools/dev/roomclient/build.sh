#!/usr/bin/env bash
# Build tools/dev/roomclient (test-only, not part of CMake/packaging). Output: $1 (default build/bin/shelf-roomclient)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/../../../build/bin/shelf-roomclient}
GEN=$(mktemp -d); trap 'rm -rf "$GEN"' EXIT
XML=/usr/share/qt6/wayland/protocols/xdg-shell/xdg-shell.xml
wayland-scanner client-header "$XML" "$GEN/xdg-shell-client-protocol.h"
wayland-scanner private-code "$XML" "$GEN/xdg-shell-protocol.c"
cc -O1 -Wall -I"$GEN" "$HERE/roomclient.c" "$GEN/xdg-shell-protocol.c" -o "$OUT" $(pkg-config --cflags --libs wayland-client x11)
echo "$OUT"
