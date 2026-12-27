#!/bin/bash
# The finished Music app in the nested session: the installed `shelf-music`, real Zen, Better Lyrics from addons.mozilla.org and a
# song on YouTube Music, steered from the shell. Needs the network. Throwaway profile, deleted afterwards; no real sound device
# (quiet-sound.sh); light or dark reaches Zen as on a real desktop (quiet-portal.sh). YouTube's adverts are waited for. The developer's Zen, its profiles and windows are never touched.
#   UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> tools/dev/music-real.sh <out> [dark|light]
# MUSIC_SCRIPT=music-logout.py: another script of this folder with the same app. MUSIC_THEME=<file>: another lyrics theme.
# MUSIC_LOCK=1: with a screen that really locks; the greeter is a stand-in as in unlock-anim.sh (no PAM, no password).
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
if [ "${MUSIC_LOCK:-0}" = 1 ] && [ -z "${MUSIC_LOCKABLE:-}" ]; then
  [ -n "${NETMOCK_PRIVATE_SYSTEM_BUS:-}" ] || exec "$here/netmock/private-system-bus.sh" "$0" "$@"
  printf '#!/bin/sh\nsleep "${FAKE_GREETER_SECS:-3}"\nexit 0\n' > "$NETMOCK_TMP/greeter"; chmod +x "$NETMOCK_TMP/greeter"
  export MUSIC_LOCKABLE=1 SHOT_LOCKER=1
  exec bwrap --dev-bind / / --ro-bind "$NETMOCK_TMP/greeter" /usr/lib/kscreenlocker_greet --die-with-parent bash "$0" "$@"
fi
[ -n "${MUSIC_LOCKABLE:-}" ] || export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
out=$(realpath -m "$1") mode=${2:-dark}
export MUSIC_TEST=$HOME/.var/app/app.zen_browser.zen/shelf-dev-real-$$
mkdir -p "$MUSIC_TEST"
trap 'rm -rf "$MUSIC_TEST"' EXIT
# the same files, only the first page is a song
cp -r "$here/../../session/music" "$MUSIC_TEST/files"
# MUSIC_PAGE=<a session/music folder>: the page's side (page.js, style sheets) from there, to try a branch of it
for f in companion/page.js userContent.css lyrics-theme.css; do [ -f "${MUSIC_PAGE:-/nonexistent}/$f" ] && cp "$MUSIC_PAGE/$f" "$MUSIC_TEST/files/$f"; done
sed -i 's|"browser.startup.homepage", "[^"]*"|"browser.startup.homepage", "'"${MUSIC_URL:-https://music.youtube.com/watch?v=dQw4w9WgXcQ}"'"|' "$MUSIC_TEST/files/user.js"
cat "$here/music-probe.js" >> "$MUSIC_TEST/files/companion/api.js"   # music_probe.py asks the page through it
# the part inside the page: YouTube Music's own, or a stand-in that writes down what it is asked
[ -f "$MUSIC_TEST/files/companion/page.js" ] || export MUSIC_STANDIN=1
[ "${MUSIC_STANDIN:-0}" = 1 ] && cp "$here/music-page-standin.js" "$MUSIC_TEST/files/companion/page.js"
python3 "$here/music-page-standin.py" "$MUSIC_TEST/files" || exit 1             # page.js runs also with a companion that doesn't know it
[ -n "${MUSIC_THEME:-}" ] && cp "$MUSIC_THEME" "$MUSIC_TEST/files/lyrics-theme.css"
mkdir "$MUSIC_TEST/bin"
cat > "$MUSIC_TEST/bin/shelf-music" <<RUN
#!/bin/bash
echo "start \$*" >> "$MUSIC_TEST/calls"
export HOME="$HOME" XDG_DATA_HOME="$HOME/.local/share" SHELF_MUSIC_PROFILE="$MUSIC_TEST/shelf-music" SHELF_MUSIC_DIR="$MUSIC_TEST/files"
exec python3 "$here/../shelf-music" "\$@"
RUN
printf '#!/bin/bash\nexport PATH="%s/bin:%s/bin:$PATH"\nexec "$@"\n' "$MUSIC_TEST" "$UIDRIVE_BUILD" > "$MUSIC_TEST/wrap"
chmod +x "$MUSIC_TEST/bin/shelf-music" "$MUSIC_TEST/wrap"
SHOT_WIDGETS="$(python3 "$here/music-shell.py" --widgets)" SHOT_SHELLCONF="$(python3 "$here/music-shell.py" --conf)" SHELL_WRAP="$MUSIC_TEST/wrap" \
  SHOT_APP_CMD="export PATH=$MUSIC_TEST/bin:\$PATH; . $here/quiet-sound.sh; . $here/quiet-portal.sh; python3 $here/${MUSIC_SCRIPT:-music-real.py} $mode; kill \$QUIET_SOUND_PIDS \$QUIET_PORTAL_PIDS" \
  SHOT_APP_WAIT=${SHOT_APP_WAIT:-480} SHOT_APP_EXITS=1 bash "$here/kwin-shot.sh" "$UIDRIVE_BUILD" "$out" "$mode-run-real"
grep -E "^(ok|FAIL|RESULT|info)|Traceback|Error" "$out/run-$mode-run-real.log"
