#!/bin/bash
# The part of a login that Shelf can change, again and again: KWin and the shell start at the same moment, as systemd starts them,
# on a private bus and a private display. Prints when what was there, in ms after that moment (median of the runs).
#   tools/dev/login-bench.sh <out-dir> <runs> <name>=<shelf-shell> [<name>=<shelf-shell>...]
# Builds take turns, so load on the computer hits all of them. Shader, font and QML caches stay between the runs of a build, as
# they do on a used computer; run 0 fills them and doesn't count. Numbers are for comparing builds; the real login is
# `budgets.sh <build> <out> live`. BENCH_REAL=1: the developer's own settings, widgets and wallpaper (copies).
set -u
OUT=$(realpath -m "${1:?out}"); RUNS=${2:?runs}; shift 2
SRC=$(cd "$(dirname "$0")/../.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT"
BUILDS=("$@")
one() {   # <dir> <shell> <cache>
  (
    OUT=$1; mkdir -p "$OUT"/{config/shelf,runtime,data,cache,desktop}; chmod 700 "$OUT/runtime"
    export XDG_CONFIG_HOME="$OUT/config" XDG_RUNTIME_DIR="$OUT/runtime" XDG_CACHE_HOME="$OUT/cache" LANG=C.UTF-8
    export SHELF_RECENT_HISTORY="$OUT/data/recent-apps.json" SHELF_RECENT_XBEL="$OUT/data/recently-used.xbel"
    unset WAYLAND_DISPLAY DISPLAY WAYLAND_SOCKET
    [ -d "$HOME/.config/fontconfig" ] && cp -r "$HOME/.config/fontconfig" "$OUT/config/"
    . "$SRC/tools/dev/own-home.sh"
    rm -rf "$OUT/cache"; mkdir -p "$3"; ln -s "$3" "$OUT/cache"
    if [ "${BENCH_REAL:-0}" = 1 ]; then
      cp "$SHELF_REAL_HOME"/.config/shelf/{shell.conf,widgets.json,desktop-icons.json,weather.json} "$OUT/config/shelf/" 2>/dev/null
      mkdir -p "$OUT/cache/shelf" && cp "$SHELF_REAL_HOME/.cache/shelf/weather.json" "$OUT/cache/shelf/" 2>/dev/null
      export SHELF_ASSETS="${SHELF_ASSETS:-$SHELF_REAL_HOME/.local/share/shelf/apple-assets}"
    fi
    export SHELF_SESSION=1 XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true KDE_SESSION_VERSION=6 SHELF_TRACE_STARTUP=1
    export XDG_CONFIG_DIRS="/etc/xdg/shelf:/etc/xdg" QT_FORCE_STDERR_LOGGING=1 QT_MESSAGE_PATTERN='%{time boot} %{message}'
    timeout 40 "$SRC/tools/dev/test-bus.sh" bash -c '
      python3 -c "import time; print(time.clock_gettime(time.CLOCK_MONOTONIC))" > "$0/t0"
      kwin_wayland_wrapper --virtual --no-lockscreen --width 1920 --height 1080 --output-count 2 > "$0/kwin.log" 2>&1 & KP=$!
      for i in $(seq 200); do s=$(ls "$XDG_RUNTIME_DIR" | grep -m1 "^wayland-[0-9]*$") && break; sleep 0.005; done
      WAYLAND_DISPLAY=$s QT_QPA_PLATFORM=wayland "$1" --replace > "$0/shell.log" 2>&1 & SP=$!
      for i in $(seq 300); do [ "$(grep -c "first frame" "$0/shell.log")" -ge 6 ] && break; sleep 0.05; done; sleep 0.7
      kill $SP 2>/dev/null; sleep 0.3; kill $KP 2>/dev/null; sleep 0.3
    ' "$OUT" "$2" > "$OUT/bus.log" 2>&1
  )
}
for ((r = 0; r <= RUNS; ++r)); do
  for b in "${BUILDS[@]}"; do one "$OUT/${b%%=*}-$r" "${b#*=}" "$OUT/cache-${b%%=*}"; done
done
python3 - "$OUT" "${BUILDS[@]%%=*}" <<'P'
import pathlib, re, statistics, sys
out, names = pathlib.Path(sys.argv[1]), sys.argv[2:]
rows = {}
for name in names:
    for d in sorted(out.glob(name + "-[1-9]*")):
        t0, seen = float((d / "t0").read_text()), {}
        for line in (d / "shell.log").read_text(errors="replace").splitlines():
            m = re.match(r"\s*(\d+\.\d+) startup: (.*)", line)
            if not m:
                continue
            what = re.sub(r" \d+ ms.*", "", m[2])
            what = re.sub(r"shelf-(desktop|menubar|dock) first frame", r"\1", what)
            seen[what] = (float(m[1]) - t0) * 1000   # the last screen counts
        if seen:
            for k, v in seen.items():
                rows.setdefault(k, {}).setdefault(name, []).append(v)
            last = max((v for k, v in seen.items() if k in ("desktop", "menubar", "dock")), default=None)
            if last:
                rows.setdefault("ALL DRAWN", {}).setdefault(name, []).append(last)
print(f"{'ms after the start':44}" + "".join(f"{n:>16}" for n in names))
for k, by in sorted(rows.items(), key=lambda r: min(statistics.median(v) for v in r[1].values())):
    print(f"{k[:43]:44}" + "".join(f"{statistics.median(by[n]):10.0f} ({len(by[n]):2})" if n in by else f"{'':16}" for n in names))
P
