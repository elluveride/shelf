#!/bin/bash
# Headless screenshot tour of the shell under KWin --virtual with shelf-glass: desktop, menu, Spotlight,
# Control Center, Dark Mode. Isolated config; uses the placeholders in ~/.local/share/shelf/placeholders.
#   tools/dev/shell-shots.sh <build-dir> <out-dir> [WxH]
set -u
[ -e /dev/dri/renderD128 ] || modprobe vgem 2>/dev/null || true
BUILD=$(realpath "${1:-build}")
OUT=$(realpath -m "${2:-/tmp/shelf-shots}")
SIZE=${3:-1440x900}
SRC=$(cd "$(dirname "$0")/../.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT/prefix" "$OUT/config" "$OUT/runtime"; chmod 700 "$OUT/runtime"
DESTDIR= cmake --install "$BUILD" --prefix "$OUT/prefix" > "$OUT/install.log" 2>&1 || { echo "install failed"; tail "$OUT/install.log"; exit 1; }
PLUGDIR=$(dirname "$(find "$OUT/prefix" -name shelf-glass.so | head -1)")/../../..
export QT_PLUGIN_PATH=$(realpath "$PLUGDIR"):${QT_PLUGIN_PATH:-}
export QML_IMPORT_PATH=$(dirname "$(find "$OUT/prefix" -type d -name ShelfKit | head -1)")
export LD_LIBRARY_PATH="$OUT/prefix/lib:${LD_LIBRARY_PATH:-}"
[ -d "$HOME/.config/fontconfig" ] && ln -s "$HOME/.config/fontconfig" "$OUT/config/fontconfig"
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

W=${SIZE%x*}; H=${SIZE#*x}
"$SRC/tools/dev/test-bus.sh" bash -c '
  OUT=$0 SRC=$1 BUILD=$2 W=$3 H=$4
  kwin_wayland --virtual --width $W --height $H --socket shelftest > "$OUT/kwin.log" 2>&1 &
  KP=$!
  for i in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/shelftest" ] && break; sleep 0.1; done
  sleep 2
  export WAYLAND_DISPLAY=shelftest QT_QPA_PLATFORM=wayland
  QSG_RENDER_LOOP=${QSG_RENDER_LOOP:-basic} "$BUILD/bin/shelf-shell" --demo > "$OUT/shell.log" 2>&1 &
  SP=$!
  sleep 4
  shot() { python3 "$SRC/tools/dev/kwin-capture.py" "$OUT/$1.png" >> "$OUT/info.txt" 2>&1; echo "shot $1" >> "$OUT/info.txt"; }
  call() { busctl --user call org.shelf.Shell /Shell org.shelf.Shell "$@" >> "$OUT/info.txt" 2>&1; sleep 1.2; }
  shot 01-desktop
  /usr/lib/qt6/bin/qml "$SRC/tools/dev/glass-apps.qml" > "$OUT/scene.log" 2>&1 &
  AP=$!; sleep 2.5
  shot 02-with-window
  call OpenMenu s "File";            shot 03-menu-file
  call OpenMenu s "apple";           shot 04-menu-apple
  call CloseAll
  call ShowSpotlight s "";           shot 05-spotlight-empty
  call ShowSpotlight s "12*7+1";     shot 06-spotlight-calc
  call ShowSpotlight s "term";       shot 07-spotlight-apps
  call CloseAll
  call ToggleControlCenter; sleep 2; shot 08-control-center
  call CloseAll
  call SetDark b true;               shot 09-dark
  call ToggleControlCenter;          shot 10-dark-cc
  kill $AP $SP 2>/dev/null; sleep 0.5; kill $KP
' "$OUT" "$SRC" "$BUILD" "$W" "$H"

cat "$OUT/info.txt" | grep -v "^$" | tail -20
echo "--- shell.log"; grep -vE "^$" "$OUT/shell.log" | head -30
