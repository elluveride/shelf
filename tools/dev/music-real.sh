#!/bin/bash
# The finished Music app in the nested session: the installed `shelf-music`, real Zen, Better Lyrics from addons.mozilla.org and a
# song on YouTube Music, steered from the shell. Needs the network. Throwaway profile, deleted afterwards; no real sound device
# (quiet-sound.sh); light or dark reaches Zen as on a real desktop (quiet-portal.sh). YouTube's adverts are waited for. The developer's Zen, its profiles and windows are never touched.
#   UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> tools/dev/music-real.sh <out> [dark|light]
# MUSIC_SCRIPT=music-logout.py: another script of this folder with the same app. MUSIC_THEME=<file>: another lyrics theme.
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
out=$(realpath -m "$1") mode=${2:-dark}
export MUSIC_TEST=$HOME/.var/app/app.zen_browser.zen/shelf-dev-real-$$ DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
mkdir -p "$MUSIC_TEST"
trap 'rm -rf "$MUSIC_TEST"' EXIT
# the same files, only the first page is a song
cp -r "$here/../../session/music" "$MUSIC_TEST/files"
sed -i 's|"browser.startup.homepage", "[^"]*"|"browser.startup.homepage", "'"${MUSIC_URL:-https://music.youtube.com/watch?v=dQw4w9WgXcQ}"'"|' "$MUSIC_TEST/files/user.js"
cat "$here/music-probe.js" >> "$MUSIC_TEST/files/companion/api.js"   # music_probe.py asks the page through it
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
