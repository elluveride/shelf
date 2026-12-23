#!/usr/bin/env bash
# Multi-monitor check: headless KWin with two outputs, the installed-layout shell, then ask KWin where every
# Shelf layer surface landed.
#   1. each output has exactly one desktop, one menu bar and one Dock;
#   2. after making the second output the main display (kscreen-doctor priority, as System Settings does) while the
#      shell runs, Spotlight opens on that output;
#   3. unplugging and re-plugging the second output (disable/enable, 3 times) keeps the shell alive, rebuilds that
#      output's desktop/menu bar/Dock, and leaves the main display's surfaces alone (same KWin windows).
#
#   tools/dev/multimon-check.sh PREFIX [OUT_DIR]     PREFIX = a DESTDIR install of the build (has usr/bin/shelf-shell)
#
# Bugs it guards: every per-screen surface mapped on the first output (two menu bars and Docks stacked on screen 1,
# screen 2 black: the layer surface took its output from QWindow::screen(), which Qt re-homes to the screen under
# (0,0)); the shell treating Qt's first screen as the main display instead of KDE's priority-1 output; a crash
# (double free) when a monitor went away; every display's surfaces being rebuilt whenever any monitor changed.
set -u
PREFIX=$(realpath "$1"); OUT=${2:-/tmp/shelf-multimon}; rm -rf "$OUT"; mkdir -p "$OUT"
HERE=$(dirname "$(realpath "$0")")
. "$(dirname "$(realpath "$0")")/own-home.sh"   # HOME and XDG dirs under OUT

dbus-run-session -- bash -c '
P=$0; OUT=$1; HERE=$2
export XDG_CONFIG_HOME=$OUT/config LANG=C.UTF-8   # fresh output layout: KWin persists kwinoutputconfig.json
mkdir -p "$XDG_CONFIG_HOME"
export QT_PLUGIN_PATH=$P/usr/lib/qt6/plugins:/usr/lib/qt6/plugins QML_IMPORT_PATH=$P/usr/lib/qt6/qml XDG_DATA_DIRS=$P/usr/share:/usr/share
QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="kwin_scripting=true" kwin_wayland --virtual --output-count 2 --width 1280 --height 800 --socket mmcheck > "$OUT/kwin.log" 2>&1 & KP=$!
for i in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/mmcheck" ] && break; sleep 0.1; done; sleep 2
export WAYLAND_DISPLAY=mmcheck
kscreen-doctor output.Virtual-0.priority.1 > /dev/null 2>&1
QT_QPA_PLATFORM=wayland "$P/usr/bin/shelf-shell" --demo > "$OUT/shell.log" 2>&1 & SP=$!
sleep "${MULTIMON_SETTLE:-7}"
where() {   # where TAG: one SURFACE line per window, into kwin.log
    cat > "$OUT/where-$1.js" <<JS
for (const w of workspace.stackingOrder) {
    const g = w.frameGeometry;
    print("SURFACE $1|" + w.internalId + "|" + w.resourceClass + "|" + (w.output ? w.output.name : "?") + "|" + g.x + "," + g.y + "," + g.width + "x" + g.height);
}
JS
    local id=$(gdbus call --session --dest org.kde.KWin --object-path /Scripting --method org.kde.kwin.Scripting.loadScript "$OUT/where-$1.js" "mm-$1" | grep -oE "[0-9]+" | head -1)
    gdbus call --session --dest org.kde.KWin --object-path /Scripting/Script$id --method org.kde.kwin.Script.run >/dev/null 2>&1
    sleep 1
}
where start
python3 "$HERE/kwin-capture.py" "$OUT/multimon.png" > /dev/null 2>&1
kscreen-doctor output.Virtual-1.priority.1 > "$OUT/priority.txt" 2>&1
sleep 2
gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.ShowSpotlight "" > /dev/null 2>&1
sleep 2
where spotlight
python3 "$HERE/kwin-capture.py" "$OUT/multimon-spotlight.png" > /dev/null 2>&1
gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.CloseAll > /dev/null 2>&1
kscreen-doctor output.Virtual-0.priority.1 > /dev/null 2>&1
sleep 2
where before
for c in 1 2 3; do
    kscreen-doctor output.Virtual-1.disable > /dev/null 2>&1; sleep 1.5
    kscreen-doctor output.Virtual-1.enable > /dev/null 2>&1; sleep 2.5
    kill -0 $SP 2>/dev/null || { echo "SHELL DIED during replug $c" > "$OUT/died.txt"; break; }
done
sleep "${MULTIMON_SETTLE:-7}"
where after
python3 "$HERE/kwin-capture.py" "$OUT/multimon-replug.png" > /dev/null 2>&1
kill $SP 2>/dev/null; sleep 0.3; kill $KP 2>/dev/null; wait 2>/dev/null
' "$PREFIX" "$OUT" "$HERE"

grep -oE "SURFACE .*" "$OUT/kwin.log" | sed "s/^SURFACE //" > "$OUT/surfaces.txt"
python3 - "$OUT/surfaces.txt" "$OUT/died.txt" <<'PY'
import os, sys, collections
rows = [l.rstrip("\n").split("|") for l in open(sys.argv[1]) if l.strip()]
def phase(tag):
    return [r for r in rows if r[0] == tag and r[2] == "shelf-shell"]
def kinds(rs):
    """(output, kind) -> [internalId]; layer surfaces have no caption, so classify by shape (outputs are 1280x800)"""
    out = collections.defaultdict(list)
    for tag, wid, cls, output, geo in rs:
        x, y, wh = geo.split(",")
        w, h = (int(v) for v in wh.split("x")); y = int(y)
        kind = ("desktop" if h >= 800 else "menubar" if h <= 40 and y % 800 < 60 else
                "dock" if y % 800 > 300 and y % 800 + h == 800 else None)
        if kind:
            out[(output, kind)].append(wid)
    return out
def one_each(rs, label, bad):
    k = kinds(rs)
    for o in ("Virtual-0", "Virtual-1"):
        for kind in ("desktop", "menubar", "dock"):
            if len(k[(o, kind)]) != 1:
                bad.append(f"{label}: {o} has {len(k[(o, kind)])} x {kind} (want 1)")
    return k
bad = []
start = phase("start")
for r in start:
    print(f"  {r[3]:10} {r[4]:22} {r[2]}")
if not start:
    bad.append("KWin reported no surfaces (script did not run?)")
one_each(start, "at start", bad)

seen = {r[1] for r in start}
new = [r for r in phase("spotlight") if r[1] not in seen]
print("  after main display -> Virtual-1, Spotlight surfaces:", [(r[3], r[4]) for r in new] or "none")
if not new:
    bad.append("Spotlight did not open")
elif any(r[3] != "Virtual-1" for r in new):
    bad.append("Spotlight opened on " + ", ".join(r[3] for r in new) + " (want the main display, Virtual-1)")

if os.path.exists(sys.argv[2]):
    bad.append(open(sys.argv[2]).read().strip())
else:
    before = kinds(phase("before"))
    after = one_each(phase("after"), "after replug", bad)
    for kind in ("desktop", "menubar", "dock"):
        if before[("Virtual-0", kind)] != after[("Virtual-0", kind)]:
            bad.append(f"replugging Virtual-1 rebuilt the main display's {kind} (KWin window changed)")
    print("  after 3 replugs of Virtual-1:", {f"{o}/{k}": len(v) for (o, k), v in sorted(after.items())})
print("FAIL\n  " + "\n  ".join(bad) if bad else
      "PASS: one desktop, menu bar and Dock per output; popups follow the main display; replug is clean")
sys.exit(1 if bad else 0)
PY
