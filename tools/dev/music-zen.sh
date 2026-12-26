#!/bin/bash
# Real Zen (Flatpak) as the Music app and an ordinary Zen beside it, in the nested session: are they told apart, does the
# artwork follow, do the buttons, keys and clicks reach the right one? Throwaway profiles, deleted afterwards; a sound server
# without speakers (quiet-sound.sh). The developer's Zen, its profiles and windows are never touched.
#   UIDRIVE_BUILD=$PWD/build UIDRIVE_OUT=<dir> tools/dev/music-zen.sh <out> [dark|light]
# MUSIC_URL=https://music.youtube.com/watch?v=...: that page instead of tools/dev/music-page (needs the network; only shows
# and pauses, because what comes next there is up to YouTube).
set -u
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
out=$1 mode=${2:-dark}
app=$HOME/.var/app/app.zen_browser.zen
export ZEN_TEST=$app/shelf-dev-music-$$ MUSIC_URL=${MUSIC_URL:-} DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
mkdir -p "$ZEN_TEST/shelf-music" "$ZEN_TEST/browser"
trap 'rm -rf "$ZEN_TEST"' EXIT
for p in shelf-music browser; do
  cat > "$ZEN_TEST/$p/user.js" <<'PREFS'
user_pref("zen.welcome-screen.seen", true);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("app.normandy.enabled", false);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("zen.window-sync.enabled", false);
user_pref("zen.session-store.restore-unsynced-windows", false);
user_pref("zen.urlbar.open-on-startup", false);
user_pref("zen.urlbar.replace-newtab", false);
user_pref("browser.tabs.warnOnClose", false);
user_pref("media.autoplay.default", 0);
PREFS
done
SHOT_WIDGETS="$(python3 "$here/music-shell.py" --widgets)" SHOT_SHELLCONF="$(python3 "$here/music-shell.py" --conf)" \
  SHELL_WRAP="bash $here/music-wrap.sh $UIDRIVE_BUILD" SHOT_APP_CMD=". $here/quiet-sound.sh; python3 $here/music-zen.py $mode; kill \$QUIET_SOUND_PIDS" \
  SHOT_APP_WAIT=${SHOT_APP_WAIT:-200} SHOT_APP_EXITS=1 bash "$here/kwin-shot.sh" "$UIDRIVE_BUILD" "$out" "$mode-run-zen"
grep -E "^(ok|FAIL|RESULT|info)|Traceback|Error" "$out/run-$mode-run-zen.log"
