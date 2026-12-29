#!/bin/bash
# Shell memory, panel opening time and idle wakeups, measured the same way for any build, in a nested KWin (--virtual,
# two 1920x1080 outputs like the owner's desk). Nothing touches the live session.
#   tools/dev/shell-perf.sh <prefix> <out-dir> [idle] [open] [leak[:cycles]]      (default: idle open)
# Every memory snapshot also keeps the smaps (<out-dir>/smaps-<state>); tools/dev/smaps-diff.py compares two of them.
# <prefix>: `cmake --install build --prefix <dir>`. Keep one prefix per build to compare them.
#   idle  memory breakdown (smaps, glibc heap, GPU buffers) and wakeups of the untouched desktop, then the same after
#         every panel has been opened and closed once ("used"), and again once closed panels had time to go ("settled")
#   open  time from the D-Bus call to the panel's surface being mapped in KWin: first and later openings
#   mem   quick (3 min): fresh, after three panels ("light", like minutes after a login), after every panel ("used")
#   states  11 min: after the start, after every panel once, after ten minutes of rest (PERF_REST_S)
#   desk  15 min: apps running and a few panels used, then the same after 11 min of rest; with PERF_REAL=1 this is the
#         state to compare with the smaps of the installed shell
#   speed 3 min: opening times (first, again), and CPU time and frame times of the open and close animations
#   reopen 5 min: panels that stay for good, opened again after they gave up their textures (PERF_SHELL_ENV=SHELF_PANEL_KEEP_MS=2000)
#   first 1 min: the first opening of every panel, nothing else
#   keepcost 12 min: what each closed panel still holds, one after the other
#   leak  opens and closes every panel <cycles> (100) times, heap and memory every tenth of the way
# PERF_REAL=1: the settings, widgets, wallpaper and desktop files of the developer (copies), as the live shell has them.
# PERF_CONFIG=<dir>: shell.conf / widgets.json to start from (copied). PERF_IDLE_S: seconds of idle sampling (60).
# PERF_CACHE=<dir>: caches (shaders, fonts, QML) that stay between runs, as on a used computer; empty ones cost memory and time.
# PERF_SHELL_ENV="A=1 B=2": extra environment of the shell (SHELF_PANEL_KEEP_MS=50: closed panels go at once, so that
# leak tests freeing and rebuilding them). Results: <out-dir>/result.json and the table on stdout.
set -u
PREFIX=$(realpath "${1:?prefix}"); OUT=$(realpath -m "${2:?out}"); shift 2
SRC=$(cd "$(dirname "$0")/../.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT"/{config/shelf,runtime,data,cache,desktop}; chmod 700 "$OUT/runtime"
export QT_PLUGIN_PATH="$(realpath "$(dirname "$(find "$PREFIX" -name shelf-glass.so | head -1)")/../../.."):${QT_PLUGIN_PATH:-}"
export QML_IMPORT_PATH="$(dirname "$(find "$PREFIX" -type d -name ShelfKit | head -1)")"
export LD_LIBRARY_PATH="$PREFIX/lib:${LD_LIBRARY_PATH:-}" XDG_CONFIG_HOME="$OUT/config" XDG_RUNTIME_DIR="$OUT/runtime"
export XDG_CACHE_HOME="$OUT/cache" LANG=C.UTF-8 XDG_DATA_DIRS="$OUT/data:$PREFIX/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export XDG_CONFIG_DIRS="$PREFIX/etc/xdg/shelf:${XDG_CONFIG_DIRS:-/etc/xdg}"
export SHELF_RECENT_HISTORY="$OUT/data/recent-apps.json" SHELF_RECENT_XBEL="$OUT/data/recently-used.xbel"
unset WAYLAND_DISPLAY DISPLAY
[ -d "$HOME/.config/fontconfig" ] && cp -r "$HOME/.config/fontconfig" "$OUT/config/"
. "$(dirname "$(realpath "$0")")/own-home.sh"   # HOME and XDG dirs under OUT
printf 'XDG_DESKTOP_DIR="%s"\n' "$OUT/desktop" > "$OUT/config/user-dirs.dirs"
if [ -n "${PERF_CACHE:-}" ]; then rm -rf "$OUT/cache"; mkdir -p "$PERF_CACHE"; ln -s "$(realpath "$PERF_CACHE")" "$OUT/cache"; fi
if [ "${PERF_REAL:-0}" = 1 ]; then   # the developer's own desktop: settings, widgets, wallpaper, desktop files (copies)
  cp "$SHELF_REAL_HOME"/.config/shelf/{shell.conf,widgets.json,desktop-icons.json,weather.json} "$OUT/config/shelf/" 2>/dev/null
  mkdir -p "$OUT/cache/shelf" && cp "$SHELF_REAL_HOME/.cache/shelf/weather.json" "$OUT/cache/shelf/" 2>/dev/null
  export SHELF_ASSETS="${SHELF_ASSETS:-$SHELF_REAL_HOME/.local/share/shelf/apple-assets}" SHELF_SESSION=1
  _desk=$(HOME=$SHELF_REAL_HOME XDG_CONFIG_HOME=$SHELF_REAL_HOME/.config xdg-user-dir DESKTOP 2>/dev/null)
  [ -d "$_desk" ] && find "$_desk" -maxdepth 1 -type f -size -20M -exec cp {} "$OUT/desktop/" \;
fi
[ -n "${PERF_CONFIG:-}" ] && cp "$PERF_CONFIG"/{shell.conf,widgets.json} "$OUT/config/shelf/" 2>/dev/null
printf '[Plugins]\nblurEnabled=false\nshelf-glassEnabled=true\noverviewEnabled=false\n' > "$OUT/config/kwinrc"
export KWIN_EFFECTS_FORCE_ANIMATIONS=1 SHELF_DEV_INPUT=1
"$SRC/tools/dev/test-bus.sh" bash -c '
  OUT=$0; SRC=$1; PREFIX=$2; shift 2
  QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="kwin_scripting=true" kwin_wayland --virtual --no-lockscreen --width 1920 --height 1080 \
    --output-count 2 --socket perf > "$OUT/kwin.log" 2>&1 & KP=$!
  for i in $(seq 100); do [ -S "$XDG_RUNTIME_DIR/perf" ] && break; sleep 0.1; done; sleep 2
  export WAYLAND_DISPLAY=perf QT_QPA_PLATFORM=wayland PREFIX
  case " $* " in *" speed "*) export SHELF_FRAME_PROBE="$OUT/frames";; esac
  env QT_FORCE_STDERR_LOGGING=1 ${PERF_SHELL_ENV:-} "$PREFIX/bin/shelf-shell" --dark > "$OUT/shell.log" 2>&1 & SP=$!
  python3 "$SRC/tools/dev/shell-perf.py" $SP "$OUT" "$@"; RC=$?
  kill $SP 2>/dev/null; sleep 1; kill $KP 2>/dev/null; exit $RC
' "$OUT" "$SRC" "$PREFIX" "$@"
RC=$?
grep -E "TypeError|ReferenceError|Unable to assign|not a type|Binding loop" "$OUT/shell.log" | sort | uniq -c | sort -rn | head
exit $RC
