#!/bin/bash
# Run by glass-bench.sh inside a kwin-shot scenario (nested session bus + WAYLAND_DISPLAY):
#   glass-bench-app.sh <surface> <stats.json> <secs> <moving|static|step|stepclose>
# step: the backdrop is still while stats run, then 2 s before the end a second window is moved under the surface
#   and the backdrop jumps (stepclose: the moved window then closes again), so the final capture shows whether the
#   glass followed a change behind it.
S=$1; OUTF=$2; SECS=$3; BD=$4
SRC=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$(dirname "$OUTF")"
# stepAt: when (ms after start) the step modes change the backdrop, matching the mover script below
/usr/lib/qt6/bin/qml "$SRC/tools/dev/glass-bench-backdrop.qml" -- "$BD" "stepAt=$(( (SECS + 2) * 1000 + 2800 ))" \
  > "$(dirname "$OUTF")/backdrop.log" 2>&1 &
sleep 2.5
# stretch it over the whole screen, under the menu bar and the Dock too (placement stops a normal window at the
# work area, and a fullscreen one would hide the shell's bars)
JS="$(dirname "$OUTF")/backdrop.js"
cat > "$JS" <<'EOF'
for (const w of workspace.windowList())
    if (w.caption === "glass-bench backdrop") {
        const g = w.output.geometry;
        w.frameGeometry = {x: g.x, y: g.y, width: g.width, height: g.height};
    } else if (w.caption === "glass-bench mover") {   // parked away from every glass surface
        const g = w.output.geometry;
        w.frameGeometry = {x: g.x + 40, y: g.y + 420, width: 460, height: 330};
    }
EOF
ID=$(gdbus call --session --dest org.kde.KWin --object-path /Scripting --method org.kde.kwin.Scripting.loadScript "$JS" glassbench | tr -dc 0-9)
gdbus call --session --dest org.kde.KWin --object-path /Scripting/Script$ID --method org.kde.kwin.Script.run > /dev/null 2>&1 \
  || gdbus call --session --dest org.kde.KWin --object-path /Scripting --method org.kde.kwin.Scripting.start > /dev/null
sleep 0.5
SH="gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell"
case $S in
  cc) $SH.ToggleControlCenter ;;
  spotlight) $SH.ShowSpotlight "" ;;
  menu) $SH.OpenMenuAt 0 ;;
  nc) $SH.ToggleNotificationCenter ;;
  dock|dockhover|desktop) ;;
esac > /dev/null
sleep 1.5
G="gdbus call --session --dest org.kde.KWin --object-path /ShelfGlass --method org.shelf.Glass"
$G.ResetStats > /dev/null
if [ "$S" = dockhover ]; then   # sweep the pointer back and forth along the Dock (1920x1080: icons at y ~1040)
  args=(); t=0
  while [ $t -lt $((SECS * 1000 - 500)) ]; do
    for x in $(seq 660 12 1260) $(seq 1260 -12 660); do args+=(move $x 1040 wait 16); done; t=$((t + 1600))
  done
  WAYLAND_DISPLAY=shot "$BENCH_FAKEINPUT" "${args[@]}" > /dev/null 2>&1 &
fi
case $BD in
  step*)
    sleep $((SECS - 2))
    # a real window slides under the surface (geometry change) while the backdrop content jumps (the QML timer,
    # same moment); stepclose then closes that window again
    case $S in
      cc|nc) TX=1360; TY=90;; spotlight) TX=730; TY=200;; menu) TX=10; TY=60;; *) TX=730; TY=860;;
    esac
    cat > "$JS.2" <<EOF
for (const w of workspace.windowList())
    if (w.caption === "glass-bench mover") {
        const g = w.output.geometry;
        w.frameGeometry = {x: g.x + $TX, y: g.y + $TY, width: 460, height: 330};
    }
EOF
    ID=$(gdbus call --session --dest org.kde.KWin --object-path /Scripting --method org.kde.kwin.Scripting.loadScript "$JS.2" glassbench2 | tr -dc 0-9)
    gdbus call --session --dest org.kde.KWin --object-path /Scripting/Script$ID --method org.kde.kwin.Script.run > /dev/null 2>&1
    sleep 2 ;;
  *) sleep "$SECS" ;;
esac
$G.Stats | sed -e "s/^('//" -e "s/',)$//" > "$OUTF"
