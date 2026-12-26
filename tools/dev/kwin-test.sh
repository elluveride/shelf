#!/bin/bash
# Headless end-to-end test of the KWin plugins: KWin --virtual + shelf-glass + shelf-decoration + shelf-shell,
# then a composited screenshot. Isolated config/prefix: touches nothing outside $OUT.
#   tools/dev/kwin-test.sh <build-dir> <out-dir>
set -u
# WSL2 has no DRM device; vgem provides a render node so KWin can composite with GL (Mesa d3d12 on WSL).
[ -e /dev/dri/renderD128 ] || modprobe vgem 2>/dev/null || true
BUILD=$(realpath "${1:-build}")
OUT=$(realpath -m "${2:-/tmp/shelf-kwin-test}")
SRC=$(cd "$(dirname "$0")/../.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT/prefix" "$OUT/config" "$OUT/runtime"; chmod 700 "$OUT/runtime"

DESTDIR= cmake --install "$BUILD" --prefix "$OUT/prefix" > "$OUT/install.log" 2>&1 || { echo "install failed"; tail "$OUT/install.log"; exit 1; }
PLUGDIR=$(dirname "$(find "$OUT/prefix" -name shelf-glass.so | head -1)")/../../..   # .../plugins
export QT_PLUGIN_PATH=$(realpath "$PLUGDIR"):${QT_PLUGIN_PATH:-}
export QML_IMPORT_PATH=$(dirname "$(find "$OUT/prefix" -type d -name ShelfKit | head -1)")
export LD_LIBRARY_PATH="$OUT/prefix/lib:${LD_LIBRARY_PATH:-}"
export XDG_CONFIG_HOME="$OUT/config" XDG_RUNTIME_DIR="$OUT/runtime" LANG=C.UTF-8
. "$(dirname "$(realpath "$0")")/own-home.sh"   # HOME and XDG dirs under OUT
unset WAYLAND_DISPLAY DISPLAY

cat > "$OUT/config/kwinrc" <<EOF
[Plugins]
blurEnabled=false
shelf-glassEnabled=true

[org.kde.kdecoration2]
library=org.shelf.decoration
theme=

[Effect-shelf-glass]
Quality=full
EOF

"$SRC/tools/dev/test-bus.sh" bash -c '
  kwin_wayland --virtual --width 1280 --height 800 --socket shelftest > "$0/kwin.log" 2>&1 &
  KP=$!
  for i in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/shelftest" ] && break; sleep 0.1; done
  sleep 2
  export WAYLAND_DISPLAY=shelftest QT_QPA_PLATFORM=wayland
  /usr/lib/qt6/bin/qml "$1/tools/dev/glass-scene.qml" > "$0/scene.log" 2>&1 &
  sleep 2
  /usr/lib/qt6/bin/qml "$1/tools/dev/glass-apps.qml" >> "$0/scene.log" 2>&1 &
  sleep 2
  "$2/bin/shelf-shell" --demo > "$0/shell.log" 2>&1 &
  sleep 3
  python3 "$1/tools/dev/kwin-capture.py" --info > "$0/info.txt" 2>&1
  python3 "$1/tools/dev/kwin-capture.py" "$0/workspace.png" >> "$0/info.txt" 2>&1
  kill %4 %3 %2 2>/dev/null; kill $KP
' "$OUT" "$SRC" "$BUILD"

cat "$OUT/info.txt"
echo "--- kwin.log (shelf / errors)"; grep -iE "shelf|error|fail|decoration|effect" "$OUT/kwin.log" | head -20
echo "--- shell.log"; tail -5 "$OUT/shell.log"
