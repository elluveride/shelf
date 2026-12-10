#!/bin/bash
# shelf-glass cost benchmark in the nested harness (kwin-shot.sh): per surface, a screen-sized backdrop animates
# behind one glass surface held open, and the effect's own counters (org.kde.KWin /ShelfGlass Stats: async GPU
# timer queries) are read after BENCH_SECS. Prints one line per surface and writes OUT/results.json + a capture each.
#   tools/dev/glass-bench.sh <build-dir> <out-dir> [cc spotlight dock menu ...]
# env: BENCH_QUALITY=full|reduced|auto (default full)  BENCH_SECS=8  BENCH_BACKDROP=moving|static
#      BENCH_KWINRC='Key=Value\n...' extra [Effect-shelf-glass] entries (e.g. Cache=false, TimingMethod=legacy)
#      BENCH_SCHEME=dark|light (default dark)
set -u
BUILD=$(realpath "${1:-build}"); OUT=$(realpath -m "${2:-$TMPDIR/glass-bench}"); shift 2
SURF=("$@"); [ ${#SURF[@]} -eq 0 ] && SURF=(cc spotlight dock menu)
SRC=$(cd "$(dirname "$0")/../.." && pwd)
Q=${BENCH_QUALITY:-full}; SECS=${BENCH_SECS:-8}; BD=${BENCH_BACKDROP:-moving}; SCHEME=${BENCH_SCHEME:-dark}
mkdir -p "$OUT"; echo "{" > "$OUT/results.json"; first=1
for s in "${SURF[@]}"; do
  d="$OUT/$s"
  SHOT_W=${SHOT_W:-1920} SHOT_H=${SHOT_H:-1080} SHOT_KWIN_ARGS=--no-lockscreen \
  SHOT_KWINRC="[Effect-shelf-glass]\nQuality=$Q\n${BENCH_KWINRC:-}" \
  SHOT_APP_CMD="bash '$SRC/tools/dev/glass-bench-app.sh' '$s' '$d/stats.json' '$SECS' '$BD'" SHOT_APP_WAIT=$((SECS + 5)) \
    bash "$SRC/tools/dev/kwin-shot.sh" "$BUILD" "$d" "$SCHEME-run-bench" > "$d.log" 2>&1
  [ -f "$d/$SCHEME-run-bench.png" ] && cp "$d/$SCHEME-run-bench.png" "$OUT/$s.png"
  stats=$(cat "$d/stats.json" 2>/dev/null || echo '{"error": "no stats"}')
  echo "$s ($Q, $BD): $stats"
  [ $first = 1 ] || echo "," >> "$OUT/results.json"; first=0
  printf '  "%s": %s\n' "$s" "$stats" >> "$OUT/results.json"
done
echo "}" >> "$OUT/results.json"
