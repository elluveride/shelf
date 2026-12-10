#!/bin/bash
# Run by glass-bench.sh inside a kwin-shot scenario (nested session bus + WAYLAND_DISPLAY):
#   glass-bench-app.sh <surface> <stats.json> <secs> <moving|static>
S=$1; OUTF=$2; SECS=$3; BD=$4
SRC=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$(dirname "$OUTF")"
/usr/lib/qt6/bin/qml "$SRC/tools/dev/glass-bench-backdrop.qml" -- "$BD" > "$(dirname "$OUTF")/backdrop.log" 2>&1 &
sleep 2.5
# stretch it over the whole screen, under the menu bar and the Dock too (placement stops a normal window at the
# work area, and a fullscreen one would hide the shell's bars)
JS="$(dirname "$OUTF")/backdrop.js"
cat > "$JS" <<'EOF'
for (const w of workspace.windowList())
    if (w.caption === "glass-bench backdrop") {
        const g = w.output.geometry;
        w.frameGeometry = {x: g.x, y: g.y, width: g.width, height: g.height};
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
  dock|desktop) ;;
esac > /dev/null
sleep 1.5
G="gdbus call --session --dest org.kde.KWin --object-path /ShelfGlass --method org.shelf.Glass"
$G.ResetStats > /dev/null
sleep "$SECS"
$G.Stats | sed -e "s/^('//" -e "s/',)$//" > "$OUTF"
