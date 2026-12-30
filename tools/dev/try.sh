#!/bin/bash
# Try Shelf in a window of the desktop you are using, without installing it. Close the window (or press Ctrl+C here) to end it.
#   tools/dev/try.sh <build-dir> [--light] [--size 1440x900] [--online]
# It gets a home folder of its own, thrown away at the end. Everything else of this computer can be read in there but not changed, and
# what could reach the real desktop isn't there: no system bus (so Shut Down, Wi-Fi and
# accounts do nothing), no session bus, no sound, and no network without --online.
# Needs a Wayland desktop, bubblewrap and KWin. The setup is that of the tests (kwin-shot.sh), in a window instead of a picture.
set -euo pipefail
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
usage() { sed -n '2,7p' "$0"; exit 2; }
[ $# -ge 1 ] && [ -f "$1/CMakeCache.txt" ] || usage
build=$(realpath "$1"); shift
look=dark size=1440x900 net=(--unshare-net)
while [ $# -gt 0 ]; do
  case $1 in
    --light) look=light ;;
    --size) size=${2:?}; shift; [[ $size =~ ^[0-9]+x[0-9]+$ ]] || usage ;;
    --online) net=() ;;
    *) usage ;;
  esac
  shift
done
command -v bwrap >/dev/null || { echo "bubblewrap is missing: sudo pacman -S bubblewrap"; exit 1; }
run=/run/user/$(id -u)
outer=${WAYLAND_DISPLAY:-}; [ -z "$outer" ] || [ "${outer#/}" != "$outer" ] || outer=${XDG_RUNTIME_DIR:-$run}/$outer
[ -S "$outer" ] || { echo "This needs a Wayland desktop (WAYLAND_DISPLAY)"; exit 1; }

work=$(mktemp -d "${TMPDIR:-/tmp}/shelf-try.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/shim"
cat > "$work/shim/kwin_wayland" <<'E'
#!/bin/bash
a=(); for x in "$@"; do [ "$x" = --virtual ] || a+=("$x"); done
WAYLAND_DISPLAY=$TRY_OUTER exec /usr/bin/kwin_wayland --wayland-display "$TRY_OUTER" "${a[@]}"
E
chmod +x "$work/shim/kwin_wayland"
echo "Starting Shelf in a window. Its keyboard shortcuts work once the window has the keyboard to itself: its title says which key does that."
code=0
bwrap --ro-bind / / --dev-bind /dev /dev --proc /proc --tmpfs /tmp --tmpfs /run/dbus --tmpfs "$run" --chmod 0700 "$run" --ro-bind "$outer" "$run/outer" \
  --bind "$work" "$work" --bind "$build" "$build" "${net[@]}" --unshare-pid --die-with-parent \
  --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv DISPLAY --unsetenv SHELF_REAL_HOME --setenv TRY_OUTER "$run/outer" --setenv TMPDIR /tmp \
  --setenv PATH "$work/shim:$PATH" --setenv SHOT_W "${size%x*}" --setenv SHOT_H "${size#*x}" \
  --setenv SHOT_APP_EXITS 1 --setenv SHOT_APP_WAIT 86400 --setenv SHOT_APP_CMD 'while pgrep -x kwin_wayland >/dev/null; do sleep 1; done' \
  "$here/kwin-shot.sh" "$build" "$work/out" "$look-run-try" > "$work/log" 2>&1 || code=$?
if [ ! -s "$work/out/shell-$look-run-try.log" ] && ! [ -S "$work/out/runtime/shot" ]; then
  echo "It didn't start:"; tail -n 15 "$work/log" "$work/out/kwin-$look-run-try.log" 2>/dev/null; exit 1
fi
echo "Ended."
