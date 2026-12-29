#!/bin/bash
# Full-shell visual scenarios under headless KWin (--virtual) with shelf-glass + shelf-decoration.
#   tools/dev/kwin-shot.sh <build-dir> <out-dir> <scenario>... [-- shelf-shell args]
# scenario: desktop | spotlight[:query] | cc | menu:<name> | settings[:<pane>] | widgets-edit[:kind] | widgets-nc |
#   dark-*/light-* (prefix) ; one PNG each. ~/.config/shelf is cleared once per run, so later scenarios see what
#   earlier ones persisted (widgets.json): a scenario is a shell restart.
# settings[:<pane>] also starts System Settings on that pane once the shell is up (SHOT_SETTINGS_WAIT s, default 3).
# run[-label]: once the shell is up, start SHOT_APP_CMD (bash -c, own process group, killed after capture) and wait
#   SHOT_APP_WAIT seconds (default 8), e.g. SHOT_APP_CMD='zen --profile /root/zen-profile' kwin-shot.sh b o dark-run-zen
# SHOT_PRE_CMD='...' runs a helper inside each scenario's bus right after the shell starts (fake MPRIS player,
#   tools/dev/shot-notify.sh <set> for extra notifications); it is killed after the capture.
# hud | hud-brightness | hud-muted: shows the volume (7/16) / brightness (7/16) / muted HUD just before capture.
# SHOT_KWIN_ARGS="--output-count 2" adds nested KWin flags (two W x H outputs side by side). The nested KWin exports
#   shelf-glass's org.shelf.DevInput (SHELF_DEV_INPUT=1: touchpad gesture injection, tools/dev/gesture.py) and logs
#   KWin script print() to kwin-<scenario>.log (tools/dev/kwin-js.sh).
# SHOT_PREFIX=<dir>: run this installed prefix instead of installing <build-dir> (an older build to compare with).
# Exit code 1: one of our own programs crashed (test-bus.sh, crashes.py). Core files are off, SHELF_CORES=1 turns them on.
# Needs placeholders (tools/placeholders.py) or an asset pack. Touches nothing outside <out-dir>.
set -u
[ -e /dev/dri/renderD128 ] || modprobe vgem 2>/dev/null || true
BUILD=$(realpath "${1:-build}"); OUT=$(realpath -m "${2:-/tmp/shelf-shot}"); shift 2
SCEN=(); while [ $# -gt 0 ] && [ "$1" != "--" ]; do SCEN+=("$1"); shift; done; [ "${1:-}" = "--" ] && shift
EXTRA=("$@")
SRC=$(cd "$(dirname "$0")/../.." && pwd)
W=${SHOT_W:-1440}; H=${SHOT_H:-900}
rm -rf "$OUT"; mkdir -p "$OUT/prefix" "$OUT/config" "$OUT/runtime"; chmod 700 "$OUT/runtime"
if [ -n "${SHOT_PREFIX:-}" ]; then cp -a --reflink=auto "$SHOT_PREFIX/." "$OUT/prefix/"
else DESTDIR= cmake --install "$BUILD" --prefix "$OUT/prefix" > "$OUT/install.log" 2>&1 || { echo "install failed"; tail "$OUT/install.log"; exit 1; }
fi
PLUGDIR=$(dirname "$(find "$OUT/prefix" -name shelf-glass.so | head -1)")/../../..
export QT_PLUGIN_PATH=$(realpath "$PLUGDIR"):${QT_PLUGIN_PATH:-}
export QML_IMPORT_PATH=$(dirname "$(find "$OUT/prefix" -type d -name ShelfKit | head -1)")
export LD_LIBRARY_PATH="$OUT/prefix/lib:${LD_LIBRARY_PATH:-}"
export XDG_CONFIG_HOME="$OUT/config" XDG_RUNTIME_DIR="$OUT/runtime" LANG=C.UTF-8
unset WAYLAND_DISPLAY DISPLAY
export XCURSOR_THEME=Shelf XCURSOR_SIZE=24   # as startshelf
printf '[Plugins]\nblurEnabled=false\nshelf-glassEnabled=true\norg.shelf.missioncontrolEnabled=true\noverviewEnabled=false\n\n[org.kde.kdecoration2]\nlibrary=org.shelf.decoration\ntheme=\nShowToolTips=false\n\n[Outline]\nQmlPath=kwin/outline/shelf/outline.qml\n' > "$OUT/config/kwinrc"
# shell settings start clean every run (pins/toggles from one scenario must not leak into the next);
# SHOT_SHELLCONF="[Dock]\nmagnification=true" seeds ~/.config/shelf/shell.conf
rm -rf "$OUT/config/shelf"; mkdir -p "$OUT/config/shelf"
# the user's fontconfig (grayscale AA, like macOS): without it the nested session renders subpixel-AA colour fringes
[ -d "${HOME}/.config/fontconfig" ] && cp -r "${HOME}/.config/fontconfig" "$OUT/config/"
. "$(dirname "$(realpath "$0")")/own-home.sh"   # HOME and XDG dirs under OUT
[ -n "${SHOT_SHELLCONF:-}" ] && printf "$SHOT_SHELLCONF\n" > "$OUT/config/shelf/shell.conf"
# SHOT_WIDGETS='{"version":1,"widgets":[...]}' seeds ~/.config/shelf/widgets.json (layouts beyond the defaults)
[ -n "${SHOT_WIDGETS:-}" ] && printf '%s\n' "$SHOT_WIDGETS" > "$OUT/config/shelf/widgets.json"
# SHOT_CC='{"version":1,"items":[{"id":"wifi","col":0,"row":0},...]}' seeds Control Center's layout
[ -n "${SHOT_CC:-}" ] && printf '%s\n' "$SHOT_CC" > "$OUT/config/shelf/controlcenter.json"
# Apple menu > Recent Items reads/writes files under OUT, never the developer's real launch history or
# recently-used.xbel; SHOT_RECENT=1 seeds a demo history (tools/dev/shot-recent.sh)
mkdir -p "$OUT/data"
# ~/Desktop is OUT/desktop: shots never show or change the developer's files; SHOT_DESKTOP=1 puts a few there
mkdir -p "$OUT/desktop"
printf 'XDG_DESKTOP_DIR="%s"\n' "$OUT/desktop" > "$OUT/config/user-dirs.dirs"
if [ "${SHOT_DESKTOP:-0}" = 1 ]; then
  mkdir -p "$OUT/desktop/Track Season"
  echo "6 x 800" > "$OUT/desktop/Workout.txt"; echo x > "$OUT/desktop/Physics Lab Report Final Draft.pdf"
  python3 -c "from PIL import Image; Image.radial_gradient('L').resize((640, 400)).save('$OUT/desktop/Screenshot 2026-12-23 at 9.41.00 AM.png')"
fi
export SHELF_RECENT_HISTORY="$OUT/data/recent-apps.json" SHELF_RECENT_XBEL="$OUT/data/recently-used.xbel"
[ "${SHOT_RECENT:-0}" = 1 ] && bash "$(dirname "$0")/shot-recent.sh" "$OUT/data"
# Like a Shelf session: the installed /etc/xdg/shelf defaults (kwinrc, kdeglobals = ShelfDark) are in XDG_CONFIG_DIRS
# (KDE installs SYSCONFDIR files to the absolute /etc for any prefix, so on the test box they land in /etc/xdg/shelf)
for d in "$OUT/prefix/etc/xdg/shelf" /etc/xdg/shelf; do [ -d "$d" ] && { export XDG_CONFIG_DIRS="$d:${XDG_CONFIG_DIRS:-/etc/xdg}"; break; }; done
[ -z "${SHOT_PREFIX:-}" ] && [ -f "$BUILD/generated/kwin/kwinrc-motion" ] && { echo; cat "$BUILD/generated/kwin/kwinrc-motion"; } >> "$OUT/config/kwinrc"
# Without a graphics card a Shelf session is flat; here the glass is wanted all the same, drawn by the processor
ls /dev/dri/renderD* >/dev/null 2>&1 || [ -n "${SHOT_FLAT:-}" ] || printf '\n[Effect-shelf-glass]\nQuality=full\n' >> "$OUT/config/kwinrc"
# SHOT_KWINRC='[Effect-shelf-glass]\nQuality=off' appends to the nested kwinrc (e.g. to shoot the no-blur fallback)
[ -n "${SHOT_KWINRC:-}" ] && printf "\n$SHOT_KWINRC\n" >> "$OUT/config/kwinrc"
# QML effects are looked up in XDG data dirs: expose the source package without installing it
mkdir -p "$OUT/data/kwin/effects"; rm -rf "$OUT/data/kwin/effects/org.shelf.missioncontrol"
if [ -z "${SHOT_PREFIX:-}" ]; then   # an older build brings its own effects and motion settings
  cp -r "$SRC/kwin/effects/missioncontrol/package" "$OUT/data/kwin/effects/org.shelf.missioncontrol"
  cp "$BUILD/generated/kwin/missioncontrol/MCTokens.qml" "$OUT/data/kwin/effects/org.shelf.missioncontrol/contents/ui/"
fi
# vgem looks like a software renderer to KWin, which then refuses every animation effect (scale, magiclamp,
# Mission Control's springs still run). Real GPUs don't need this.
export KWIN_EFFECTS_FORCE_ANIMATIONS=1
# installed data (colour schemes, the terminal block font, ...) must be findable like on a real install
export XDG_DATA_DIRS="$OUT/data:$OUT/prefix/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"

crashed=0
for sc in "${SCEN[@]}"; do
  args=(); name=${sc//[^A-Za-z0-9_-]/_}; s=$sc
  scheme=""
  case $s in dark-*) args+=(--dark); scheme=ShelfDark; s=${s#dark-};; light-*) args+=(--light); scheme=ShelfLight; s=${s#light-};; esac
  notify=0; kate=""; settings=""; runapp=0
  case $s in settings) settings=appearance;; settings:*) settings=${s#settings:};; esac
  case $s in kate|switcher|kate-dockmenu|kate-mc|kate-expose|kate-mc-spaces) kate=open;; kate-menu*) kate=${s#kate-menu}; kate=${kate#:}; kate=${kate:-1};; esac
  case $s in run|run-*) runapp=1;; esac
  case $s in hud*) ;; kate*) ;; settings*) ;; run|run-*) ;; switcher) ;; shot3) ;; dockmenu) ;; restart) ;; mc) ;; apps) args+=(--open apps);; apps:*) args+=(--open "$s");; banner) notify=1;; nc) notify=1; args+=(--open nc);; desktop) ;; app) ;; *) args+=(--open "$s");; esac
  # The shell applies ShelfLight/ShelfDark (plasma-apply-colorscheme) when it starts, but a fresh config holds the
  # ShelfDark cascade from /etc/xdg/shelf, so an app started right after the shell (Kate in kate-*) raced that
  # rewrite of kdeglobals and came up half dark in light-* scenarios. A real session keeps the last applied scheme in
  # ~/.config/kdeglobals; mirror that by applying the scenario's scheme before anything starts.
  SHOT_SCHEME="$scheme" SHOT_SETTINGS="$settings" "$SRC/tools/dev/test-bus.sh" bash -c '
    OUT=$0; SRC=$1; BUILD=$2; NAME=$3; W=$4; H=$5; APP=$6; NOTIFY=$7; KATE=$8; RUNAPP=$9; shift 9
    [ -n "${SHOT_SCHEME:-}" ] && QT_QPA_PLATFORM=offscreen plasma-apply-colorscheme "$SHOT_SCHEME" > "$OUT/scheme-$NAME.txt" 2>&1
    # --no-lockscreen: KWin 6.8 locked the fresh nested session at start (every capture showed the lock screen)
    # (SHOT_LOCKER=1 keeps the locker: only for tools/dev/unlock-anim.sh, which puts a stand-in in place of the greeter)
    # SHELF_DEV_INPUT: shelf-glass exports org.shelf.DevInput (touchpad gesture injection, tools/dev/gesture.py)
    # kwin_scripting logging: KWin script print() lands in kwin-<scenario>.log (tools/dev/kwin-js.sh reads it back)
    QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="kwin_scripting=true" SHELF_DEV_INPUT=1 kwin_wayland --virtual $([ "${SHOT_LOCKER:-0}" = 1 ] || echo --no-lockscreen) --width $W --height $H ${SHOT_KWIN_ARGS:-} --socket shot > "$OUT/kwin-$NAME.log" 2>&1 &
    KP=$!
    for i in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/shot" ] && break; sleep 0.1; done; sleep 2
    export WAYLAND_DISPLAY=shot QT_QPA_PLATFORM=wayland
    # with SHELF_TEST_BUS=all the bus starts KDE services too: on this display, not on none
    dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM
    # only a Shelf session takes Cmd+Tab off the KWin task switcher
    case $NAME in *switcher*) export SHELF_SESSION=1;; esac
    ${SHELL_WRAP:-} "$OUT/prefix/bin/shelf-shell" "$@" > "$OUT/shell-$NAME.log" 2>&1 &
    SP=$!
    # SHOT_PRE_CMD: a helper started inside the private bus of this scenario once the shell runs (own process group, killed
    # after the capture), e.g. a fake MPRIS player (shell/tests/fake-mpris.py) or tools/dev/shot-notify.sh stack
    if [ -n "${SHOT_PRE_CMD:-}" ]; then
      sleep 1.5
      setsid bash -c "$SHOT_PRE_CMD" > "$OUT/pre-$NAME.log" 2>&1 &
      PCP=$!
    fi
    if [ "$NOTIFY" = 1 ]; then
      sleep 1.5
      N="gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications --method org.freedesktop.Notifications.Notify"
      $N "Messages" 0 "org.shelf.textedit" "Coach Brecht" "Tempo run moved to 6:15 AM tomorrow. Bring spikes for strides after." "[]" "{}" 0 > "$OUT/notify-$NAME.txt" 2>&1
      $N "Calendar" 0 "org.shelf.calculator" "CAP Stan/Eval" "Test roster due Thursday 1900" "[\"default\", \"Open\", \"snooze\", \"Snooze\"]" "{}" 0 >> "$OUT/notify-$NAME.txt" 2>&1
    fi
    if [ -n "$KATE" ]; then
      sleep 1.5
      QT_QPA_PLATFORMTHEME=kde kate -n --startanon > "$OUT/kate-$NAME.log" 2>&1 &
      KTP=$!
      sleep 6
      if [ "$KATE" != open ]; then
        gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.OpenMenuAt "$KATE" > "$OUT/menuat-$NAME.txt" 2>&1
        sleep 1
      fi
    fi
    if [ -n "${SHOT_SETTINGS:-}" ]; then
      sleep 1
      # SHOT_SETTINGS_ENV="QT_SCALE_FACTOR=2": per-app env (settings-shots.sh renders only Settings @2x)
      env ${SHOT_SETTINGS_ENV:-} "$OUT/prefix/bin/shelf-settings" --pane "$SHOT_SETTINGS" > "$OUT/settings-$NAME.log" 2>&1 &
      STP=$!
      sleep "${SHOT_SETTINGS_WAIT:-3}"
    fi
    if [ "$RUNAPP" = 1 ] && [ -n "${SHOT_APP_CMD:-}" ]; then
      sleep 1.5
      setsid bash -c "$SHOT_APP_CMD" > "$OUT/run-$NAME.log" 2>&1 &
      RAP=$!
      # SHOT_APP_EXITS=1: go on as soon as the command is done (test scripts), SHOT_APP_WAIT is then the limit
      if [ "${SHOT_APP_EXITS:-0}" = 1 ]; then
        for i in $(seq "${SHOT_APP_WAIT:-8}"); do kill -0 $RAP 2>/dev/null || break; sleep 1; done
      else
        sleep "${SHOT_APP_WAIT:-8}"
      fi
    fi
    [ "$APP" = 1 ] && { sleep 1.5; /usr/lib/qt6/bin/qml "$SRC/tools/dev/glass-apps.qml" > "$OUT/app-$NAME.log" 2>&1 & }
    sleep 4; sleep "${SHOT_DELAY:-0}"   # SHOT_DELAY: extra settle time on a loaded box (slow first frame)
    case $NAME in *mc*|*expose*)
      sleep 1
      SC="Shelf Mission Control"; case $NAME in *expose*) SC="Shelf App Expose";; *spaces*) SC="Shelf Mission Control Spaces";; esac
      case $NAME in *spaces*) gdbus call --session --dest org.kde.KWin --object-path /VirtualDesktopManager --method org.kde.KWin.VirtualDesktopManager.createDesktop 1 "Desktop 2" >/dev/null 2>&1;; esac
      gdbus call --session --dest org.kde.kglobalaccel --object-path /component/kwin --method org.kde.kglobalaccel.Component.invokeShortcut "$SC" > "$OUT/mc-$NAME.txt" 2>&1
      sleep 1.2;; esac
    case $NAME in *restart*) gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.Session restart >/dev/null; sleep 1;; esac
    case $NAME in *dockmenu*)
      DM=org.shelf.terminal; [ -n "$KATE" ] && DM=org.kde.kate
      gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.DockMenu "$DM" > "$OUT/dockmenu-$NAME.txt" 2>&1; sleep 1
      ;; esac
    case $NAME in *shot3*) for i in 1 2; do gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.Screenshot 3 >/dev/null; sleep 1.2; done;; esac
    case $NAME in *hud*)   # the HUD hides after 1.5 s, so show it right before the capture
      HK=volume; HV=0.4375; case $NAME in *brightness*) HK=brightness;; *muted*) HV=0.0;; esac
      gdbus call --session --dest org.shelf.Shell --object-path /Shell --method org.shelf.Shell.ShowHud "$HK" "$HV" > "$OUT/hud-$NAME.txt" 2>&1
      sleep 0.5;; esac
    # The real chord, held during the capture: SwitcherNext over D-Bus leaves Cmd up, and the switcher then commits at
    # once (its release poll reads no Cmd), so only the stand-in windows were left in the shot
    case $NAME in *switcher*)
      [ -x "$BUILD/bin/shelf-fakeinput" ] || bash "$SRC/tools/dev/fakeinput/build.sh" "$BUILD/bin/shelf-fakeinput" >/dev/null
      "$BUILD/bin/shelf-fakeinput" keydown 125 wait 100 key 15 wait 6000 keyup 125 > "$OUT/input-$NAME.txt" 2>&1 &
      SWP=$!; sleep 1.5;; esac
    # SHOT_INPUT="move 400 300 click ..." drives the real pointer/keyboard first (tools/dev/fakeinput);
    # SHOT_INPUT_<scenario> (non-alphanumerics as _, e.g. SHOT_INPUT_light_widgets_edit) overrides it per scenario
    IV="SHOT_INPUT_${NAME//[^A-Za-z0-9_]/_}"; SHOT_INPUT="${!IV:-${SHOT_INPUT:-}}"
    if [ -n "${SHOT_INPUT:-}" ]; then
      [ -x "$BUILD/bin/shelf-fakeinput" ] || bash "$SRC/tools/dev/fakeinput/build.sh" "$BUILD/bin/shelf-fakeinput" >/dev/null
      if [ -n "${SHOT_INPUT_AT:-}" ]; then
        # capture SHOT_INPUT_AT seconds into the sequence while it keeps running (mid-drag states: KWin releases
        # fake-input buttons when the client exits, so a "held" frame must be taken while it is alive)
        WAYLAND_DISPLAY=shot "$BUILD/bin/shelf-fakeinput" $SHOT_INPUT > "$OUT/input-$NAME.txt" 2>&1 &
        FIP=$!
        sleep "$SHOT_INPUT_AT"
      else
        WAYLAND_DISPLAY=shot "$BUILD/bin/shelf-fakeinput" $SHOT_INPUT > "$OUT/input-$NAME.txt" 2>&1
        sleep "${SHOT_INPUT_SETTLE:-0.6}"
      fi
    fi
    python3 "$SRC/tools/dev/kwin-capture.py" "$OUT/$NAME.png" > "$OUT/cap-$NAME.txt" 2>&1
    [ -n "${FIP:-}" ] && wait "$FIP" 2>/dev/null
    [ -n "${SWP:-}" ] && wait "$SWP" 2>/dev/null
    if ! kill -0 $SP 2>/dev/null; then wait $SP; echo "SHELL DIED (exit $?)" >> "$OUT/cap-$NAME.txt"; fi
    [ -n "${RAP:-}" ] && { kill -- -$RAP 2>/dev/null; sleep 0.5; kill -9 -- -$RAP 2>/dev/null; }
    [ -n "${PCP:-}" ] && { kill -- -$PCP 2>/dev/null; sleep 0.3; kill -9 -- -$PCP 2>/dev/null; }
    [ -n "${KTP:-}" ] && kill $KTP 2>/dev/null; [ -n "${STP:-}" ] && kill $STP 2>/dev/null; kill $SP 2>/dev/null; sleep 0.3; kill $KP
  ' "$OUT" "$SRC" "$BUILD" "$name" "$W" "$H" "$(case $s in app|switcher|kate-mc|kate-expose|kate-mc-spaces) echo 1;; *) echo 0;; esac)" "$notify" "$kate" "$runapp" "${args[@]}" "${EXTRA[@]}"
  [ $? = 99 ] && crashed=1   # test-bus.sh has named the program
  echo "$name: $(tr '\n' ' ' < "$OUT/cap-$name.txt")"
  grep -E "qrc:|Error|error|TypeError|ReferenceError|not a type|Cannot" "$OUT/shell-$name.log" | sort -u | head -12
  [ -f "$OUT/settings-$name.log" ] && grep -E "qrc:|Error|error|TypeError|ReferenceError|not a type|Cannot|warning" "$OUT/settings-$name.log" | sort -u | head -12
done
exit $crashed
